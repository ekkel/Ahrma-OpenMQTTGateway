// Approved V2.1 boards, U6 only. Standalone scanner, no network stack. Updates only in dedicated OTA profiles.
#include <Arduino.h>
#ifdef AHRMA_RC012
#  if !(defined(AHRMA_UPDATE_U6) && defined(AHRMA_U6_BOOT_0101)) || defined(AHRMA_DISCOVERY_U5) || defined(AHRMA_DISCOVERY_U6) || defined(AHRMA_U6_ROLLBACK_TEST_011)
#    error "Unexpected RC012 profile"
#  endif
extern "C" const char ahrmaCandidate012[] = "AHRMA-G1-U6-RC012";
#endif

#include <NimBLEDevice.h>
#include <driver/uart.h>
#include <esp_mac.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <nvs_flash.h>
#include <esp_system.h>
#include <ahrma/ScannerV1.h>
#include <ahrma/Boards.h>
#include "DuplicateFilter.h"
#include "ScannerActivity.h"
#ifdef AHRMA_UPDATE_U6
#include "Update010.h"
#ifdef AHRMA_U6_BOOT_0101
#include "BootSignal0101.h"
#endif
#endif

#if !defined(AHRMA_U6_SCANNER) || !defined(CONFIG_IDF_TARGET_ESP32)
#error "Use the dedicated Ahrma V2.1 U6 scanner target"
#endif

namespace {
namespace linkv1 = ahrma::v1;
using linkv1::Observation;
using linkv1::Type;
constexpr uart_port_t port = UART_NUM_1;
constexpr int txPin = 19, rxPin = 18;
constexpr size_t capacity = 64;
constexpr uint32_t maxAgeMs = 1000;

// The only writer outside loop() is the NimBLE host task. Do not retain BLE pointers.
struct ScanRing {
  portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
  Observation slots[capacity];
  size_t first = 0, depth = 0, peak = 0;
  uint32_t received = 0, dropped = 0, unsupported = 0;

  void reject() {
    portENTER_CRITICAL(&mux);
    ++received;
    ++unsupported;
    portEXIT_CRITICAL(&mux);
  }

  void push(const Observation& obs) {
    portENTER_CRITICAL(&mux);
    ++received;
    if (depth == capacity) {
      first = (first + 1) % capacity;
      --depth;
      ++dropped;
    }
    slots[(first + depth) % capacity] = obs;
    if (++depth > peak)
      peak = depth;
    portEXIT_CRITICAL(&mux);
  }

  void clear() {
    portENTER_CRITICAL(&mux);
    dropped += depth;
    first = depth = 0;
    portEXIT_CRITICAL(&mux);
  }

  bool pop(Observation& out) {
    portENTER_CRITICAL(&mux);
    bool found = depth != 0;
    if (found) {
      out = slots[first];
      first = (first + 1) % capacity;
      --depth;
    }
    portEXIT_CRITICAL(&mux);
    return found;
  }

  void snapshot(linkv1::Health& h) {
    portENTER_CRITICAL(&mux);
    h.depth = depth;
    h.peak = peak;
    h.received = received;
    h.dropped = dropped;
    h.unsupported = unsupported;
    portEXIT_CRITICAL(&mux);
  }
} ring;

class Reports final : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* device) override {
    const auto& bytes = device->getPayload();
    size_t adv = device->getAdvLength();
    if (!device->isLegacyAdvertisement() || adv > 31 || bytes.size() < adv || bytes.size() - adv > 31) {
      ring.reject();
      return;
    }
    Observation obs{};
    obs.capturedMs = millis();
    const auto* address = device->getAddress().getBase();
    for (size_t i = 0; i < 6; ++i)
      obs.mac[i] = address->val[5 - i];
    obs.addressType = device->getAddress().getType();
    obs.eventType = device->getAdvType();
    obs.rssi = device->getRSSI();
    obs.active = true;
    obs.advLen = adv;
    obs.rspLen = bytes.size() - adv;
    if (!bytes.empty())
      memcpy(obs.data, bytes.data(), bytes.size());
    ring.push(obs);
  }
} reports;

NimBLEScan* scan = nullptr;
QueueHandle_t uartEvents = nullptr;
linkv1::Encoder encoder;
linkv1::Receiver receiver;
linkv1::Health health{};
uint8_t greeting[linkv1::HelloSize];
uint64_t session, peer;
uint32_t seq, lastReply, lastHello, lastStatus, retrySince, failedDeliveries;
size_t wireSize, wirePos;
uint32_t lastProgress;
bool enabled, sendingAdv;
ahrma::u6::DuplicateFilter duplicates;
ahrma::u6::ScannerActivity activity;
constexpr int ledPin = 17;
constexpr bool ledActiveHigh = true; // Verify polarity on Gateway 1.
bool ledReady, ledOn;
Observation pendingReport{};
uint64_t pendingPeer;
uint8_t retries;
constexpr uint32_t retryDelay[] = {1000, 5000, 30000};

bool openUart() {
  uart_config_t cfg{};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_driver_install(port, 2048, 0, 32, &uartEvents, 0) != ESP_OK)
    return false;
  if (uart_param_config(port, &cfg) != ESP_OK ||
      uart_set_pin(port, txPin, rxPin, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    uart_driver_delete(port);
    return false;
  }
  return true;
}

void receive(uint32_t now) {
  uart_event_t event;
  for (int i = 0; i < 32 && xQueueReceive(uartEvents, &event, 0) == pdTRUE; ++i) {
    if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
        event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
      ++health.uartErrors;
      receiver.loseSync();
    }
  }
  uint8_t bytes[128];
  int n = uart_read_bytes(port, bytes, sizeof(bytes), 0);
  if (n < 0)
    ++health.uartErrors;
  for (int i = 0; i < n; ++i) {
    linkv1::Frame f{};
    auto eventKind = receiver.feed(bytes[i], now, f);
    if (eventKind == linkv1::Event::Pending)
      continue;
#ifdef AHRMA_UPDATE_U6
    if (eventKind == linkv1::Event::Complete && f.type == update010::request) {
      // Preserve the single writer and frame boundaries. The host can retry.
      if (peer && f.session == session && !wireSize)
        u6ota::respond(f, port, encoder);
      continue;
    }
#endif
    if (eventKind != linkv1::Event::Complete || !linkv1::scannerReply(f, session)) {
      ++health.uartErrors;
      continue;
    }
    uint64_t id = linkv1::get(f.payload + 2, 8);
    if (peer != id) {
      ring.clear();
      duplicates.reset();
      activity = {};
      pendingPeer = 0;
    }
    peer = id;
    lastReply = now;
  }
  if (peer && now - lastReply >= 65000) {
    peer = 0;
    duplicates.reset();
    activity = {};
    pendingPeer = 0;
    ring.clear();
    lastHello = now - 2000;
  }
}

void supervise(uint32_t now) {
  if (!scan || health.mode == 3)
    return;
  if (scan->isScanning()) {
    health.mode = 1;
    retries = 0;
    return;
  }
  if (health.mode == 1) {
    ++health.scanErrors;
    health.mode = 0;
    retrySince = now;
  }
  if (now - retrySince < retryDelay[retries])
    return;
  ++health.restarts;
  duplicates.reset();
  activity = {};
  pendingPeer = 0;
  retrySince = now;
  if (scan->start(0, false, false)) {
    health.mode = 1;
    retries = 0;
  } else {
    ++health.scanErrors;
    if (++retries == 3)
      health.mode = 3;
  }
}

void stageFrame(Type type, const uint8_t* payload, size_t n, uint32_t now) {
  wireSize = encoder.encode(type, session, seq++, payload, n);
  wirePos = 0;
  lastProgress = now;
  sendingAdv = type == Type::Adv;
}

// Control timers bypass the data ring. Never interleave two encoded frames.
void transmit(uint32_t now) {
  if (!wireSize) {
    if (now - lastHello >= (peer ? 30000u : 2000u)) {
      lastHello = now;
      stageFrame(Type::Hello, greeting, sizeof(greeting), now);
    } else if (now - lastStatus >= 5000) {
      lastStatus = now;
      health.uptime = now;
      health.heap = ESP.getFreeHeap();
      health.minHeap = ESP.getMinFreeHeap();
      duplicates.expire(millis(), maxAgeMs);
      ring.snapshot(health);
      health.dropped += failedDeliveries;
      uint8_t p[linkv1::StatusSize];
      health.pack(p);
      stageFrame(Type::Status, p, sizeof(p), now);
#ifdef AHRMA_UPDATE_U6
    } else if (u6ota::transfer.phase == update010::Writing ||
               u6ota::transfer.phase == update010::Verified ||
               u6ota::transfer.phase == update010::Restarting) {
      return; // Keep Hello and health active. Samples remain bounded by the ring.
#endif
    } else if (peer) {
      Observation obs;
      if (!ring.pop(obs))
        return;
      if (millis() - obs.capturedMs > maxAgeMs) {
        ++failedDeliveries;
        return;
      }
      if (duplicates.skip(obs, activity.loaded()))
        return;
      uint8_t p[78];
      size_t n = linkv1::packAdv(obs, p);
      if (!n) {
        ++failedDeliveries;
        return;
      }
      pendingReport = obs;
      pendingPeer = peer;
      stageFrame(Type::Adv, p, n, now);
    } else {
      return;
    }
  }
  int n = uart_tx_chars(port, reinterpret_cast<const char*>(encoder.wire + wirePos), wireSize - wirePos);
  if (n > 0) {
    wirePos += n;
    lastProgress = now;
    if (wirePos == wireSize) {
      if (sendingAdv) {
        ++health.sent;
        if (pendingPeer && pendingPeer == peer) {
          duplicates.sent(pendingReport);
          activity.sent(now);
        }
      }
      wireSize = 0;
    }
  } else if (n < 0 || now - lastProgress > 200) {
    ++health.uartErrors;
    if (sendingAdv)
      ++failedDeliveries;
    // A delimiter lets the peer discard an incomplete block before resuming.
    encoder.wire[0] = 0;
    wirePos = 0;
    wireSize = 1;
    lastProgress = now;
    sendingAdv = false;
  }
}
} // namespace

void setup() {
  uint8_t mac[6];
  if (esp_efuse_mac_get_default(mac) != ESP_OK || !ahrma::approvedRole(ahrma::approvedBoards, mac, true))
    return; // Do not touch U5's Ethernet pins or any other board.
#ifdef AHRMA_UPDATE_U6
  if (memcmp(mac, update010::u6, sizeof(mac))) return;
#endif
  const esp_partition_t* app = esp_ota_get_running_partition();
  if (!app || app->size != 0x330000 || (app->address != 0x10000 && app->address != 0x340000))
    return;
#ifdef AHRMA_UPDATE_U6
  if (nvs_flash_init() != ESP_OK) return;
  u6ota::init(app);
#endif
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, ledActiveHigh ? LOW : HIGH);
  ledReady = true;
  if (!openUart())
    return;
#ifdef AHRMA_UPDATE_U6
  if (NimBLEDevice::init(""))
#else
  if (nvs_flash_init() == ESP_OK && NimBLEDevice::init(""))
#endif
    scan = NimBLEDevice::getScan();
  if (scan) {
    scan->setMaxResults(0);
    scan->setScanCallbacks(&reports, true);
    scan->setDuplicateFilter(0);
    scan->setActiveScan(true);
    scan->setScanResponseTimeout(300);
    scan->setInterval(100);
    scan->setWindow(100);
    health.mode = scan->start(0, false, false) ? 1 : 0;
  } else {
    health.mode = 3;
  }
  if (health.mode != 1)
    ++health.scanErrors;
  esp_fill_random(&session, sizeof(session));
  if (!session)
    return;

#ifdef AHRMA_UPDATE_U6
  esp_fill_random(u6ota::nonce, sizeof(u6ota::nonce));
  uint8_t buildId[20];
  memcpy(buildId, u6ota::elf, sizeof(buildId));
#else
  constexpr uint8_t buildId[20] = {};
#endif
  linkv1::hello(greeting, static_cast<uint16_t>(esp_reset_reason()), buildId,
                app->address == 0x10000 ? 0 : 1, scan ? 0 : 2);
  retrySince = millis();
  lastHello = retrySince - 2000;
  lastStatus = retrySince - 5000;
  enabled = true;
}

void loop() {
  const uint32_t now = millis();
#ifdef AHRMA_UPDATE_U6
  u6ota::tick(now, enabled && peer && health.mode == 1 && scan && scan->isScanning() &&
                    now-lastReply < 35000);
#endif
  activity.tick(now);
  if (enabled) {
    receive(now);
    supervise(now);
    transmit(now);
  }
  if (ledReady) {
    bool on = activity.lit(now, enabled && health.mode == 1, peer != 0);
#ifdef AHRMA_U6_BOOT_0101
    static ahrma::u6::BootSignal0101 signal;
    const bool ready = enabled && peer && health.mode == 1 &&
                       u6ota::transfer.phase == update010::Idle && u6ota::reason == update010::Ok;
    on = signal.lit(now, ready, on);
#endif
    if (on != ledOn) {
      digitalWrite(ledPin, on == ledActiveHigh ? HIGH : LOW);
      ledOn = on;
    }
  }
  vTaskDelay(1);
}
