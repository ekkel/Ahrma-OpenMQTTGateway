#pragma once

// U5 only. Many producers, one consumer (loop). Allocate the slots once,
// after BT memory reclamation. No per-message string or queue-node allocation.
#include <atomic>
namespace U5Publish {
static_assert(QueueSize > 2, "Reserve space for gateway status");
struct Slot {
  char bytes[JSON_MSG_BUFFER_MAX + 1];
};
static Slot* slots;
static size_t head;
static std::atomic<unsigned> depth{0}, peak{0}, rejected{0}, attempts{0}, oversized{0}, failed{0};
static std::atomic<uint32_t> lastDrain{0};
static std::atomic<const char*> stage{"setup"};

static void begin() {
  slots = static_cast<Slot*>(calloc(QueueSize, sizeof(Slot)));
  if (!slots || !xQueueMutex)
    THEENGS_LOG_ERROR(F("U5 publish queue unavailable" CR));
}

static bool push(const StaticJsonDocument<JSON_MSG_BUFFER>& doc, int timeout) {
  ++attempts;
  if (!slots || !xQueueMutex || !doc.size() || doc.overflowed() ||
      xSemaphoreTake(xQueueMutex, pdMS_TO_TICKS(timeout)) != pdTRUE) {
    ++rejected;
    return false;
  }
  const unsigned used = depth.load();
  const char* origin = doc["origin"] | "";
  // Keep two slots available for control/status during BLE bursts.
  const unsigned limit = strncmp(origin, "/BTtoMQTT/", 10) == 0 ? QueueSize - 2 : QueueSize;
  bool accepted = false;
  if (used < limit) {
    Slot& slot = slots[(head + used) % QueueSize];
    const size_t n = measureJson(doc);
    if (n < sizeof(slot.bytes) && serializeJson(doc, slot.bytes, sizeof(slot.bytes)) == n) {
      slot.bytes[n] = 0;
      depth = used + 1;
      if (used + 1 > peak.load())
        peak = used + 1;
      accepted = true;
    } else {
      ++oversized;
    }
  }
  xSemaphoreGive(xQueueMutex);
  if (!accepted)
    ++rejected;
  return accepted;
}

// Only the loop consumes. Move the front into private storage before unlocking.
// ArduinoJson can then parse in place without retaining pointers into the ring.
static bool pop(Slot& out) {
  if (!depth.load() || xSemaphoreTake(xQueueMutex, pdMS_TO_TICKS(10)) != pdTRUE)
    return false;
  out = slots[head];
  head = (head + 1) % QueueSize;
  --depth;
  xSemaphoreGive(xQueueMutex);
  lastDrain = millis();
  return true;
}
} // namespace U5Publish
