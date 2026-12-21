#pragma once
#include "../shared/ahrma/DiscoveryIO.h"

namespace discovery009 {
enum class Phase { Waiting, Measuring, Complete, Aborted };
static Phase phase = Phase::Waiting;
static const char* detail = "waiting_for_pair";
static Matrix matrix;
static uint64_t session;
static uint32_t previousBeacon, lastRx, lastReport;
static bool opened, dirty = true;

static void stopRun(const char* reason) {
  phase = Phase::Aborted;
  detail = reason;
  dirty = true;
}

static uint8_t readPins() {
  uint8_t mask = 0;
  for (unsigned i = 0; i < columns; ++i)
    if (gpio_get_level(gpio_num_t(inputs[i]))) mask |= 1u << i;
  return mask;
}

static void handleFrame(const wire::Frame& frame) {
  if (phase == Phase::Waiting) {
    if (!matches(frame, Kind::Ready, frame.session, frame.sequence)) return;
    const bool paired = session == frame.session && previousBeacon &&
                        frame.sequence == previousBeacon + 1 && millis() - lastRx < 1600;
    previousBeacon = frame.sequence;
    session = frame.session;
    lastRx = millis();
    if (!paired) return;
    for (int pin : inputs)
      if (!floatingInput(pin)) return stopRun("input_setup");
    if (uart_set_pin(AhrmaU5::port, 16, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK ||
        !send(AhrmaU5::port, AhrmaU5::encoder, Kind::Start, session, frame.sequence))
      return stopRun("start_tx");
    phase = Phase::Measuring;
    detail = "sampling";
    dirty = true;
    return;
  }
  if (phase != Phase::Measuring) return;
  const unsigned step = matrix.next;
  if (matches(frame, Kind::Fault, session, step)) return stopRun("u6_probe_fault");
  if (step == steps && matches(frame, Kind::Done, session, steps)) {
    phase = Phase::Complete;
    detail = "patterns_only";
    dirty = true;
    return;
  }
  if (step >= steps || !matches(frame, Kind::Sample, session, step))
    return stopRun("unexpected_frame");
  const uint8_t a = readPins();
  delay(2);
  const uint8_t b = readPins();
  delay(2);
  const uint8_t c = readPins();
  if (!matrix.record(step, a, b, c) ||
      !send(AhrmaU5::port, AhrmaU5::encoder, Kind::Ack, session, step))
    return stopRun("sample_ack");
  lastRx = millis();
}

static void publishMatrix() {
  if (millis() - lastReport < (dirty ? 500u : 30000u)) return;
  static StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc.clear();
  const char* states[] = {"waiting", "measuring", "complete", "aborted"};
  doc["origin"] = "/U5toMQTT/hardware";
  doc["state"] = states[unsigned(phase)];
  doc["detail"] = detail;
  doc["steps"] = matrix.next;
  doc["uptime_ms"] = millis();
  doc["run"] = uint32_t(session);
  if (phase == Phase::Complete) {
    auto pins = doc.createNestedArray("u5_gpio");
    for (int pin : inputs) pins.add(pin);
    for (unsigned i = 0; i < 2; ++i) {
      auto row = doc.createNestedObject(i ? "u6_gpio1" : "u6_gpio3");
      row["pattern"] = patterns[i];
      auto values = row.createNestedArray("observed");
      auto noise = row.createNestedArray("unstable_bits");
      auto results = row.createNestedArray("result");
      for (unsigned j = 0; j < columns; ++j) {
        values.add(matrix.seen[i][j]);
        noise.add(matrix.noisy[i][j]);
        results.add(matrix.result(i, j));
      }
    }
  }
  if (doc.overflowed() || measureJson(doc) >= JSON_MSG_BUFFER_MAX) {
    doc.clear();
    doc["origin"] = "/U5toMQTT/hardware";
    doc["state"] = "report_overflow";
  }
  dirty = !enqueueJsonObject(doc, 0);
  lastReport = millis();
}

// Called by the network loop only. No MQTT command, no pin arguments.
static void poll(bool online) {
  if (!online) {
    if (phase == Phase::Measuring) stopRun("network_or_ota");
    previousBeacon = 0;
    dirty = true;
    return;
  }
  if (!opened && phase == Phase::Waiting) {
    if (millis() < 15000) return;
    opened = localRole(false) && AhrmaU5::openLink();
    if (!opened) stopRun("identity_or_uart");
  }
  if (phase == Phase::Measuring && millis() - lastRx > 500) stopRun("response_timeout");
  if (phase == Phase::Waiting || phase == Phase::Measuring) {
    uart_event_t e;
    for (unsigned i = 0; i < 32 && xQueueReceive(AhrmaU5::events, &e, 0) == pdTRUE; ++i) {
      if (e.type == UART_FIFO_OVF || e.type == UART_BUFFER_FULL ||
          e.type == UART_FRAME_ERR || e.type == UART_PARITY_ERR)
        return stopRun("uart_error");
    }
    uint8_t buf[128];
    const int n = uart_read_bytes(AhrmaU5::port, buf, sizeof(buf), 0);
    if (n < 0) return stopRun("uart_read");
    for (int i = 0; i < n; ++i) {
      wire::Frame f{};
      auto event = AhrmaU5::receiver.feed(buf[i], millis(), f);
      if (event == wire::Event::Complete) handleFrame(f);
      else if (event != wire::Event::Pending && phase == Phase::Measuring)
        return stopRun("invalid_frame");
    }
  }
  publishMatrix();
}
} // namespace discovery009

void pollHardware009(bool online) {
  discovery009::poll(online);
}
