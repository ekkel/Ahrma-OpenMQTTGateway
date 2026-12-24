#pragma once

// Legacy trial and Gateway 3 hybrid are mutually exclusive.
#ifdef AHRMA_HYBRID_016
#  if defined(AHRMA_U6_ACK_TRIAL) || defined(AHRMA_U5_NETWORK) || !defined(ZgatewayBT)
#    error "Hybrid needs local BLE and exclusive UART2"
#  endif
#  include <esp_mac.h>
#  include <driver/gpio.h>
#endif
#ifdef AHRMA_U6_ACK_TRIAL
#  include <esp_mac.h>
#  include <esp_random.h>
#  include <driver/gpio.h>
#  include <nvs.h>
#endif
#include <driver/uart.h>

#if !defined(CONFIG_IDF_TARGET_ESP32) || defined(ZgatewaySERIAL)
#  error "Ahrma diagnostics require an ESP32 with dedicated UART2"
#endif

namespace AhrmaU6 {
constexpr uart_port_t port = UART_NUM_2;
static QueueHandle_t events = nullptr;
static bool ready = false;
static uint8_t frame[16], used = 0;
static char versionHex[17] = {};
static uint32_t bytesRead, versions, sensors, badChecksum, badHeader, rxErrors, dropped;
static uint32_t lastReport, windowStart;
static uint8_t attempts;
static bool reported, reportedVersion;

#if defined(AHRMA_HYBRID_016) || defined(AHRMA_U6_ACK_TRIAL)
static bool sendAck() {
  constexpr uint8_t ack[] = {0xff, 0xff, 2, 1, 3};
  constexpr gpio_num_t tx = GPIO_NUM_16;
  bool ok = uart_set_pin(port, tx, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) == ESP_OK;
  if (ok) {
    int written = uart_write_bytes(port, ack, sizeof(ack));
    ok = uart_wait_tx_done(port, pdMS_TO_TICKS(50)) == ESP_OK && written == sizeof(ack);
  }
  // Release even on a partial write or timeout.
  esp_err_t reset = gpio_reset_pin(tx);
  esp_err_t floating = gpio_set_pull_mode(tx, GPIO_FLOATING);
  return ok && reset == ESP_OK && floating == ESP_OK;
}
#endif

#ifdef AHRMA_HYBRID_016
static hybrid016::Ack ledAck;
static bool gateway3() {
#ifdef AHRMA_HYBRID_017
  return AhrmaU5Profile::allowed();
#else
  const uint8_t expected[] = {0x34,0x86,0x5d,0x22,0x1b,0xf0};
  uint8_t mac[6];
  return esp_efuse_mac_get_default(mac)==ESP_OK && !memcmp(mac,expected,6);
#endif
}
static void confirm(uint32_t nowMs, bool online, bool versionFrame) {
  if (versionFrame) ledAck.version(frame);
  if (!ready || !ledAck.take(nowMs,online,versionFrame) || !gateway3()) return;
  if (sendAck()) ++ledAck.sent;
  else ++ledAck.failures;
  reported=false;
}
#endif

static void begin() {
#ifdef AHRMA_HYBRID_016
  if (!gateway3()) return;
#endif
  if (uart_is_driver_installed(port))
    return;
  uart_config_t cfg = {};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_driver_install(port, 2048, 0, 32, &events, 0) != ESP_OK)
    return;
  if (uart_param_config(port, &cfg) != ESP_OK ||
      uart_set_pin(port, UART_PIN_NO_CHANGE, 35, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    uart_driver_delete(port);
    return;
  }
  ready = true;
}

static void hex(char* dst, const uint8_t* src, size_t count) {
  constexpr char digits[] = "0123456789ABCDEF";
  while (count--) {
    *dst++ = digits[*src >> 4];
    *dst++ = digits[*src++ & 15];
  }
  *dst = 0;
}

#ifdef AHRMA_U6_ACK_TRIAL
enum class Trial { Idle, Drain, Wait, Locked, Sent, Failed, Expired };
static Trial trial = Trial::Idle;
static char challenge[25];
static uint32_t issued, requested, beforeVersions, beforeSensors;

static bool target() {
  const uint8_t expected[] = {0x34, 0x86, 0x5d, 0x22, 0x08, 0x48};
  uint8_t mac[6];
  return ready && !strcmp(gateway_name, "AHRMA_08048") && !strcmp(mqtt_topic, "EpicDrive/") &&
         esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK && !memcmp(mac, expected, sizeof(mac));
}

static bool pending() {
  return trial == Trial::Drain || trial == Trial::Wait;
}

static void resetSession() {
  challenge[0] = 0;
  if (pending())
    trial = Trial::Expired;
  reported = false;
}

// Absence of the key is the only eligible state. Commit before routing TX.
static bool available(bool consume) {
  nvs_handle_t handle;
  if (nvs_open("ahrma_ack", NVS_READWRITE, &handle) != ESP_OK)
    return false;
  uint8_t value;
  bool ok = nvs_get_u8(handle, "trial1", &value) == ESP_ERR_NVS_NOT_FOUND;
  if (ok && consume)
    ok = nvs_set_u8(handle, "trial1", 1) == ESP_OK && nvs_commit(handle) == ESP_OK;
  nvs_close(handle);
  return ok;
}

static void request(const char* payload) {
  if (!payload || !challenge[0] || strcmp(payload, challenge) ||
      millis() - issued >= 60000 || !target() || ProcessLock)
    return;
  challenge[0] = 0;
  requested = millis();
  trial = Trial::Drain;
}

static void onVersion(bool online) {
  if (trial != Trial::Wait || !online || millis() - requested >= 2000 ||
      memcmp(frame + 4, "1.4", 3) || !target())
    return;
  trial = Trial::Locked;
  reported = false;
  if (!available(true))
    return;
  beforeVersions = versions;
  beforeSensors = sensors;
  trial = sendAck() ? Trial::Sent : Trial::Failed;
}
#endif

static void publishSensor(const uint8_t* packet, uint32_t received, uint32_t sequence,
                          uint32_t nowMs, bool online) {
  if (nowMs - windowStart >= 1000) {
    windowStart = nowMs;
    attempts = 0;
  }
  // queueLength is sampled by emptyQueue(). Bound bursts even within one poll.
  if (!online || attempts >= 8 || queueLength + attempts >= QueueSize - 2) {
    ++dropped;
    return;
  }
  ++attempts;
  char raw[33], mac[13];
  hex(raw, packet, 16);
  hex(mac, packet + 4, 6);
  StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc["origin"] = "/U6toMQTT/frame";
  doc["mac"] = mac;
  doc["rx_ms"] = received;
  doc["seq"] = sequence;
  doc["type"] = 4;
  doc["raw"] = raw;
  doc["byte10"] = packet[10];
  doc["byte11"] = packet[11];
  doc["byte12"] = packet[12];
  doc["byte13"] = packet[13];
  doc["byte14"] = packet[14];
#ifdef AHRMA_HYBRID_016
  doc["source"] = "u6_legacy";
  doc["rssi"] = -int(packet[10]);
  doc["temperature_raw"] = packet[14];
  doc["battery_indicator"] = packet[13];
  doc["battery_low_alert_confirmed"] = false;
#endif
  if (doc.overflowed() || !enqueueJsonObject(doc))
    ++dropped;
}

static void sensor(uint32_t nowMs, bool online) {
  ++sensors;
#ifdef AHRMA_HYBRID_016
  confirm(nowMs,online,false);
  hybridFilter.receive(frame,nowMs,sensors);
#else
  publishSensor(frame,nowMs,sensors,nowMs,online);
#endif
}

static void feed(uint8_t byteIn, uint32_t nowMs, bool online) {
  frame[used++] = byteIn;
  while (used) {
    if (frame[0] == 0xff && (used == 1 || frame[1] == 0xff)) {
      if (used < 3)
        return;
      const uint8_t length = frame[2];
      if ((length == 5 || length == 13) &&
          (used < 4 || frame[3] == (length == 5 ? 0x7f : 4))) {
        if (used < length + 3)
          return;
        uint8_t sum = 0;
        for (unsigned i = 2; i < length + 2u; ++i)
          sum += frame[i];
        if (sum == frame[length + 2]) {
          if (length == 5) {
            if (!versionHex[0])
              hex(versionHex, frame, 8);
            ++versions;
#ifdef AHRMA_HYBRID_016
            confirm(nowMs,online,true);
#endif
#ifdef AHRMA_U6_ACK_TRIAL
            onVersion(online);
#endif
          } else {
            sensor(nowMs, online);
          }
          used = 0;
          return;
        }
        ++badChecksum;
      } else {
        ++badHeader;
      }
    }
    // Slide by one to retain overlapping sync bytes after truncation or noise.
    --used;
    memmove(frame, frame + 1, used);
  }
}

static void poll(bool online) {
  const uint32_t nowMs = millis();
#ifdef AHRMA_U6_ACK_TRIAL
  if (!online || (pending() && nowMs - requested >= 2000))
    resetSession();
#endif
  if (ready) {
    uart_event_t event;
    for (int i = 0; i < 32 && xQueueReceive(events, &event, 0) == pdTRUE; ++i) {
      if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
          event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
        ++rxErrors;
        used = 0;
      }
    }
    uint8_t chunk[256];
    for (int i = 0; i < 4; ++i) {
      int n = uart_read_bytes(port, chunk, sizeof(chunk), 0);
      if (n < 0)
        ++rxErrors;
      if (n <= 0) {
#ifdef AHRMA_U6_ACK_TRIAL
        if (n == 0 && trial == Trial::Drain) {
          used = 0;
          trial = Trial::Wait;
        }
#endif
        break;
      }
      bytesRead += n;
      for (int j = 0; j < n; ++j)
        feed(chunk[j], nowMs, online);
    }
  }
#ifdef AHRMA_HYBRID_016
  if (auto* p = hybridFilter.due(nowMs)) {
    if (online && queueLength < QueueSize-2 && (nowMs-windowStart>=1000 || attempts<8)) {
      publishSensor(p->bytes,p->at,p->seq,nowMs,true);
      p->active=false;
    }
  }
#endif
  if (!online || queueLength >= QueueSize - 2 ||
      (reported && nowMs - lastReport < 60000 && (reportedVersion || !versionHex[0])))
    return;
  lastReport = nowMs;
  reported = true;
  reportedVersion = versionHex[0] != 0;
  StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc["origin"] = "/U6toMQTT/status";
  doc["ready"] = ready;
#ifdef AHRMA_HYBRID_016
#ifdef AHRMA_HYBRID_017
  doc["profile"] = "G3-U5-017";
#else
  doc["profile"] = "G3-U5-016";
#endif
  doc["ack_sent"] = ledAck.sent;
  doc["ack_failures"] = ledAck.failures;
  doc["ack_blocked"] = ledAck.blocked;
  doc["ack_version_ok"] = ledAck.known;
  doc["u6_suppressed"] = hybridFilter.suppressed;
  doc["u6_full"] = hybridFilter.full;
  doc["u6_expired"] = hybridFilter.expired;
#endif
#ifdef AHRMA_U6_ACK_TRIAL
  if (target()) {
    if (trial == Trial::Idle || trial == Trial::Expired) {
      if (available(false)) {
        uint8_t randomBytes[12];
        esp_fill_random(randomBytes, sizeof(randomBytes));
        hex(challenge, randomBytes, sizeof(randomBytes));
        issued = nowMs;
        doc["ack_challenge"] = challenge;
      } else {
        trial = Trial::Locked;
      }
    }
    const char* states[] = {"idle", "draining", "waiting", "locked", "tx_done", "failed", "expired"};
    doc["ack_state"] = states[static_cast<unsigned>(trial)];
    if (trial == Trial::Sent || trial == Trial::Failed) {
      doc["ack_versions"] = beforeVersions;
      doc["ack_sensors"] = beforeSensors;
    }
  }
#endif
  doc["uptime_ms"] = nowMs;
  doc["rx_bytes"] = bytesRead;
  doc["version_frames"] = versions;
  if (versionHex[0])
    doc["first_version_raw"] = versionHex;
  doc["sensor_frames"] = sensors;
  doc["bad_checksum"] = badChecksum;
  doc["bad_header"] = badHeader;
  doc["uart_errors"] = rxErrors;
  doc["sensor_dropped"] = dropped;
  if (!doc.overflowed())
    enqueueJsonObject(doc);
}
} // namespace AhrmaU6
