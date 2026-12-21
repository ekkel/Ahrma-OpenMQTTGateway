#pragma once
#include "../shared/ahrma/DiscoveryIO.h"

namespace discovery009 {
enum class Phase { Waiting, Measuring, Complete, Partial, Aborted };
static Phase phase = Phase::Waiting;
static const char* detail = "waiting_for_pair";
static Matrix matrix;
static uint64_t session;
static uint32_t previousBeacon, lastRx, lastReport;
static bool opened, dirty = true;

static Info lastInfo, failures[2];
static unsigned failureStep[2], pingCount, page, faultSeq;
static uint8_t idle, varying;
static uint32_t started, startMs, pingMs[pings], maxAck, sampleAcks;
static bool remoteFault, haveInfo, baseline, lastPingConfirmed;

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
    started = lastRx = millis();
    phase = Phase::Measuring;
    detail = "sampling";
    dirty = true;
    return;
  }
  if (phase != Phase::Measuring) return;
  const unsigned step = matrix.next;
  const auto seq = frame.sequence;
  const bool ping = pingCount < pings;
  const bool fault = matches(frame, Kind::Fault, session, seq);
  if (fault) {
    const Kind stage = Kind(frame.payload[19]);
    const bool valid =
        (stage == Kind::Ready && !pingCount && !seq) ||
        (stage == Kind::Ping && !step && seq < pings &&
         (seq == pingCount || seq + 1 == pingCount)) ||
        (stage == Kind::Sample && !ping && seq < total &&
         (seq == step || seq + 1 == step)) ||
        (stage == Kind::Skip && !ping && seq < total &&
         (seq == step || (matrix.skipped[seq/span] && failureStep[seq/span] == seq)));
    if (!valid) return stopRun("invalid_fault_sequence");
  }
  const bool skip = !ping && step < total && matches(frame, Kind::Skip, session, step);
  const Kind expected = ping ? Kind::Ping : step < total ? Kind::Sample : Kind::Done;
  if (!fault && !skip && !matches(frame, expected, session, ping ? pingCount : step))
    return stopRun("unexpected_frame");
  lastRx = millis();
  lastInfo.unpack(frame.payload);
  haveInfo = true;
  if (fault) {
    // The sample may already have been counted before its ACK failed.
    remoteFault = true;
    faultSeq = seq;
    return stopRun(errorName(lastInfo.error));
  }
  if (expected != Kind::Sample && !lastInfo.released) return stopRun("not_released");
  if (ping) {
    if (!pingCount) startMs = lastRx - started;
    const auto mask = readPins();
    if (!pingCount) idle = mask;
    varying |= idle ^ mask;
    baseline = true;
    if (pingCount) pingMs[pingCount-1] = lastInfo.rtt;
    if (!send(AhrmaU5::port, AhrmaU5::encoder, Kind::Pong, session, pingCount))
      return stopRun("pong_tx");
    ++pingCount;
    return;
  }
  if (!step) {
    pingMs[pings-1] = lastInfo.rtt;
    lastPingConfirmed = true;
  } else if (step % span || !matrix.skipped[step/span-1]) {
    ++sampleAcks;
    if (lastInfo.rtt > maxAck) maxAck = lastInfo.rtt;
  }
  if (skip) {
    if (!matrix.skip(step, lastInfo)) return stopRun("invalid_skip");
    failures[step/span] = lastInfo;
    failureStep[step/span] = step;
    if (!send(AhrmaU5::port, AhrmaU5::encoder, Kind::Resume, session, step))
      return stopRun("resume_tx");
    return;
  }
  if (step == total) {
    phase = matrix.samples == total ? Phase::Complete : Phase::Partial;
    detail = phase == Phase::Complete ? "patterns_only" : "line_skipped";
    dirty = true;
    return;
  }
  const uint8_t a = readPins();
  delay(2);
  const uint8_t b = readPins();
  delay(2);
  const uint8_t c = readPins();
  if (!matrix.record(step, lastInfo.local, a, b, c)) return stopRun("invalid_level");
  if (!send(AhrmaU5::port, AhrmaU5::encoder, Kind::Ack, session, step))
    return stopRun("sample_ack_tx");
}

// Keep each page small and never enqueue while a U6 probe may be biased.
static void publishMatrix() {
  if (phase == Phase::Measuring || millis() - lastReport < (dirty ? 500u : 30000u)) return;
  static StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc.clear();
  const char* states[] = {"waiting", "measuring", "complete", "partial", "aborted"};
  doc["origin"] = "/U5toMQTT/hardware";
  doc["build"] = "009.1";
  doc["state"] = states[unsigned(phase)];
  doc["detail"] = detail;
  doc["steps"] = matrix.samples;
  doc["uptime_ms"] = millis();
  doc["run"] = uint32_t(session);
  doc["page"] = page;
  const unsigned pages = phase == Phase::Waiting ? 1 : 6;
  doc["pages"] = pages;
  if (!page) {
    doc["test"] = "summary";
    doc["next"] = matrix.next;
    doc["pings_received"] = pingCount;
    if (remoteFault) {
      doc["fault_seq"] = faultSeq;
      doc["elapsed_ms"] = lastInfo.elapsed;
      doc["local"] = lastInfo.local;
      doc["stage"] = lastInfo.stage == Kind::Ping ? "ping" :
                     lastInfo.stage == Kind::Skip ? "resume" :
                     lastInfo.stage == Kind::Sample ? "probe" : "setup";
      if (lastInfo.stage == Kind::Sample && faultSeq < total) {
        doc["gpio"] = sources[faultSeq/span];
        doc["expected"] = level(faultSeq);
      }
    }
    if (haveInfo) doc["last_released"] = lastInfo.released;
  } else if (page == 1) {
    doc["test"] = "baseline";
    auto pins = doc.createNestedArray("u5_gpio");
    for (int pin : inputs) pins.add(pin);
    auto src = doc.createNestedArray("u6_gpio");
    for (int pin : sources) src.add(pin);
    doc["samples"] = pingCount;
    if (baseline) {
      doc["u5_idle"] = idle;
      doc["u5_changed"] = varying;
      doc["u6_idle"] = lastInfo.idle;
      doc["u6_changed"] = lastInfo.varying;
    }
  } else if (page == 2) {
    doc["test"] = "uart";
    if (pingCount) doc["start_to_ping_ms"] = startMs;
    auto times = doc.createNestedArray("ping_rtt_ms");
    for (unsigned i = 0; i < pings; ++i)
      if (i+1 < pingCount || lastPingConfirmed)
        times.add(pingMs[i]);
    doc["sample_acks"] = sampleAcks;
    if (sampleAcks) doc["max_sample_ack_ms"] = maxAck;
    doc["lease_ms"] = leaseMs;
  } else if (page < 5) {
    const unsigned i = page - 3;
    doc["test"] = "line";
    doc["gpio"] = sources[i];
    doc["pattern"] = patterns[i];
    if (matrix.skipped[i]) {
      doc["error"] = errorName(failures[i].error);
      doc["failed_step"] = failureStep[i];
      doc["expected"] = level(failureStep[i]);
      doc["local"] = failures[i].local;
      doc["elapsed_ms"] = failures[i].elapsed;
      doc["released"] = failures[i].released;
    }
    auto passes = doc.createNestedArray("passes");
    for (const auto& row : matrix.rows[i]) {
      auto pass = passes.createNestedObject();
      pass["count"] = row.count;
      pass["local"] = row.local;
      auto values = pass.createNestedArray("observed");
      auto noise = pass.createNestedArray("unstable_bits");
      for (unsigned j = 0; j < columns; ++j) {
        values.add(row.seen[j]);
        noise.add(row.noisy[j]);
      }
    }
    auto results = doc.createNestedArray("result");
    for (unsigned j = 0; j < columns; ++j)
      results.add(phase == Phase::Aborted ? "incomplete" : matrix.result(i,j));
  } else {
    doc["test"] = "update_prerequisites";
    doc["uart_roundtrip"] = pingCount >= 2;
    doc["baud"] = 115200;
    doc["u5_tx_rx"] = "16/35";
    doc["u6_tx_rx"] = "19/18";
    if (haveInfo) doc["u6_app_slots_mask"] = lastInfo.slots;
    doc["rom_uart"] = "unverified";
    doc["boot_en"] = "unverified";
    doc["uart_updater"] = false;
    doc["flash_tested"] = false;
  }
  if (doc.overflowed() || measureJson(doc) >= JSON_MSG_BUFFER_MAX) {
    doc.clear();
    doc["origin"] = "/U5toMQTT/hardware";
    doc["state"] = "report_overflow";
    doc["page"] = page;
  }
  const bool queued = enqueueJsonObject(doc, 0);
  if (queued) page = (page + 1) % pages;
  dirty = !queued || page != 0;
  lastReport = millis();
}

// Called by the network loop only. No MQTT command, no pin arguments.
static void poll(bool online) {
  if (!online) {
    if (phase == Phase::Measuring) stopRun("network_or_ota");
    page = 0;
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
