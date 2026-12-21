#pragma once
#include "../shared/ahrma/U5Link.h"
#include <driver/uart.h>
#include "AhrmaU5Profile.h"
#include <esp_random.h>
#include "AhrmaU5Metrics.h"

#if !defined(CONFIG_IDF_TARGET_ESP32) || defined(AHRMA_U6_RX_DIAGNOSTICS) || defined(AHRMA_U6_ACK_TRIAL) || defined(ZgatewaySERIAL) || defined(USE_BLUFI)
#  error "Ahrma U5 needs exclusive UART2 and no local radio"
#endif

namespace AhrmaU5 {
namespace wire = ahrma::v1;
constexpr uart_port_t port = UART_NUM_2;
constexpr unsigned capacity = 64;
struct Sample {
  uint32_t arrival;
  wire::Observation record;
};
struct Counters {
  uint32_t crc, framing, invalid, uart, dropped, replies, gaps, duplicates, sessions;
};
struct Snapshot {
  wire::State state;
  uint64_t session;
  uint32_t age;
  uint16_t reset;
  uint8_t slot, build[20];
  wire::Health health;
  Counters counters;
};

static QueueHandle_t samples, updates, events;
static wire::Receiver receiver;
static wire::Encoder encoder;
static wire::U5Link link;
static Counters counts{};
static uint64_t bootId;
static uint32_t txSequence;
static bool routed;
static uint32_t malformed, stale, jsonErrors, skipped, publishErrors; // Decoder task only.

static Window metrics;
#ifdef AHRMA_UPDATE_U5
} // namespace AhrmaU5
#include "AhrmaUpdate010.h"
namespace AhrmaU5 {
#endif
static bool openLink() {
  if (!AhrmaU5Profile::allowed() || uart_is_driver_installed(port))
    return false;
  esp_fill_random(&bootId, sizeof(bootId));
  if (!bootId)
    return false;
  uart_config_t cfg{};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_driver_install(port, 4096, 0, 32, &events, 0) != ESP_OK)
    return false;
  if (uart_param_config(port, &cfg) != ESP_OK ||
      uart_set_pin(port, UART_PIN_NO_CHANGE, 35, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    uart_driver_delete(port);
    return false;
  }
  return true;
}

static bool reply(const wire::Frame& f) {
  uint8_t p[wire::ReplySize];
  if (!wire::makeReply(f, bootId, p))
    return false;
  const size_t n = encoder.encode(wire::Type::HelloAck, link.session, txSequence++, p, sizeof(p));
  if (!n)
    return false;
  if (!routed) {
    if (uart_set_pin(port, 16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK)
      return false;
    routed = true;
  }
  return uart_write_bytes(port, encoder.wire, n) == static_cast<int>(n);
}

static void input(uint8_t b, uint32_t now) {
  wire::Frame f{};
  const auto event = receiver.feed(b, now, f);
  if (event == wire::Event::Pending)
    return;
  if (event != wire::Event::Complete) {
    if (event == wire::Event::BadCrc)
      ++counts.crc;
    else
      ++counts.framing;
    return;
  }
#ifdef AHRMA_UPDATE_U5
  if (bridge010::received(f)) return;
#endif
  Sample sample{};
  const auto oldSession = link.session;
  switch (link.accept(f, now, sample.record)) {
    case wire::Decision::Reply:
      if (oldSession != link.session) {
        counts.dropped += uxQueueMessagesWaiting(samples);
        xQueueReset(samples);
        txSequence = 0;
      }
      if (reply(f))
        ++counts.replies;
      else
        ++counts.uart;
      break;
    case wire::Decision::Observation:
      sample.arrival = now;
      if (xQueueSend(samples, &sample, 0) != pdTRUE) {
        Sample oldest;
        if (xQueueReceive(samples, &oldest, 0) == pdTRUE)
          ++counts.dropped;
        if (xQueueSend(samples, &sample, 0) != pdTRUE)
          ++counts.dropped;
      }
      break;
    case wire::Decision::Invalid:
      ++counts.invalid;
      break;
    default:
      break;
  }
}

// UART task never parses JSON or waits on MQTT. One snapshot replaces older telemetry.
static void readTask(void*) {
#ifdef AHRMA_UPDATE_U5
  bridge010::init();
#endif
  uint32_t last = millis() - 30000;
  wire::State previous = wire::State::Waiting;
  uint64_t previousSession = 0;
  for (;;) {
    uart_event_t event;
    for (unsigned i = 0; i < 32 && xQueueReceive(events, &event, 0) == pdTRUE; ++i) {
      if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
          event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
        ++counts.uart;
        receiver.loseSync();
      }
    }
    uint8_t bytes[256];
    const int n = uart_read_bytes(port, bytes, sizeof(bytes), pdMS_TO_TICKS(10));
    const uint32_t now = millis();
    if (n < 0) {
      ++counts.uart;
      receiver.loseSync();
    }
    for (int i = 0; i < n; ++i)
      input(bytes[i], now);
#ifdef AHRMA_UPDATE_U5
    bridge010::pump();
#endif
    const auto state = link.state(now);
    if (previous != state || previousSession != link.session || now - last >= 30000) {
      counts.gaps = link.gaps;
      counts.duplicates = link.duplicates;
      counts.sessions = link.sessions;
      Snapshot s{state, link.session, link.age(now), link.resetReason, link.slot, {}, link.health, counts};
      memcpy(s.build, link.build, sizeof(s.build));
      xQueueOverwrite(updates, &s);
      previous = state;
      previousSession = link.session;
      last = now;
    }
    if (n <= 0)
      vTaskDelay(1);
  }
}

static void publishStatus() {
#ifdef AHRMA_UPDATE_U5
  bridge010::publish();
#endif
  Snapshot s;
  if (xQueueReceive(updates, &s, 0) != pdTRUE)
    return;
  const char* names[] = {"waiting", "starting", "online", "degraded", "offline", "fault"};
  StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc["origin"] = "/U6toMQTT/status";
  doc["schema"] = 2;
  doc["source"] = "u6";
  doc["state"] = names[static_cast<unsigned>(s.state)];
  if (s.session) {
    char id[17];
    snprintf(id, sizeof(id), "%016llx", static_cast<unsigned long long>(s.session));
    doc["session"] = static_cast<char*>(id);
    doc["reset_reason"] = s.reset;
    doc["slot"] = s.slot;
    doc["build"] = ahrma::hexBytes(s.build, sizeof(s.build));
    doc["age_ms"] = s.age;
    doc["uptime_ms"] = s.health.uptime;
    doc["free_heap"] = s.health.heap;
    doc["min_heap"] = s.health.minHeap;
    doc["depth"] = s.health.depth;
    doc["peak"] = s.health.peak;
    doc["received"] = s.health.received;
    doc["sent"] = s.health.sent;
    doc["dropped"] = s.health.dropped;
    doc["unsupported"] = s.health.unsupported;
    doc["scan_errors"] = s.health.scanErrors;
    doc["uart_errors"] = s.health.uartErrors;
    doc["scan_restarts"] = s.health.restarts;
  }
  doc["u5_crc"] = s.counters.crc;
  doc["u5_framing"] = s.counters.framing;
  doc["u5_invalid"] = s.counters.invalid;
  doc["u5_uart"] = s.counters.uart;
  doc["u5_dropped"] = s.counters.dropped;
  doc["replies"] = s.counters.replies;
  doc["gaps"] = s.counters.gaps;
  doc["duplicates"] = s.counters.duplicates;
  doc["sessions"] = s.counters.sessions;
  doc["bad_ad"] = malformed;
  doc["stale"] = stale;
  doc["skipped"] = skipped;
  doc["json_errors"] = jsonErrors;
  doc["publish_errors"] = publishErrors;
  if (doc.overflowed() || measureJson(doc) >= JSON_MSG_BUFFER_MAX || !enqueueJsonObject(doc))
    ++publishErrors;
  doc.clear();
  doc["origin"] = "/U6toMQTT/availability";
  doc["state"] = names[static_cast<unsigned>(s.state)];
  if (!enqueueJsonObject(doc))
    ++publishErrors;

  // Separate document to preserve the existing scanner status and its capacity.
  doc.clear();
  doc["origin"] = "/U5toMQTT/performance";
  doc["uptime_ms"] = millis();
  doc["processed"] = metrics.processUs.count;
  doc["expired"] = metrics.expired;
  doc["depth_peak"] = metrics.maxDepth;
  doc["wait_ms"] = metrics.waitMs.mean();
  doc["wait_max_ms"] = metrics.waitMs.peak;
  doc["process_us"] = metrics.processUs.mean();
  doc["process_max_us"] = metrics.processUs.peak;
  doc["decoder_calls"] = metrics.decoderUs.count;
  doc["decoder_us"] = metrics.decoderUs.mean();
  doc["maintenance_calls"] = metrics.maintenanceUs.count;
  doc["maintenance_us"] = metrics.maintenanceUs.mean();
  doc["enqueue_calls"] = metrics.enqueueUs.count;
  doc["enqueue_us"] = metrics.enqueueUs.mean();
#ifdef AHRMA_U5_INDEX
  // Phase totals in milliseconds per window. Keep existing per-call means in us.
  doc["models_checked"] = metrics.examined;
  doc["models_parsed"] = metrics.parsed;
  doc["model_hits"] = metrics.hits;
  doc["parse_errors"] = metrics.failures;
  doc["select_ms"] = uint32_t(metrics.selectUs / 1000);
  doc["parse_ms"] = uint32_t(metrics.parseUs / 1000);
  doc["match_ms"] = uint32_t(metrics.matchUs / 1000);
  doc["extract_ms"] = uint32_t(metrics.extractUs / 1000);
  doc["epic_direct"] = metrics.direct;
  doc["epic_us"] = metrics.direct ? uint32_t(metrics.directUs / metrics.direct) : 0;
#endif
  if (!doc.overflowed() && enqueueJsonObject(doc))
    metrics = Window{};
  else
    ++publishErrors;
}
} // namespace AhrmaU5
