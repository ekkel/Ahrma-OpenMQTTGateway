#pragma once

// U5 only. Many producers, one consumer (loop). Allocate the slots once,
// after BT memory reclamation. No per-message string or queue-node allocation.
#include <atomic>
#include "AhrmaQueuePolicy.h"
namespace U5Publish {
static_assert(QueueSize > 2, "Reserve space for gateway status");
struct Slot {
  bool ble;
  char bytes[JSON_MSG_BUFFER_MAX + 1];
};
static Slot* slots;
static size_t head;
static unsigned capacity = QueueSize;
static unsigned blePending; // Guarded by xQueueMutex.
static std::atomic<unsigned> fullBle{0}, fullDiscovery{0}, fullOther{0}, invalid{0}, lockTimeout{0}, connects{0};
static std::atomic<unsigned> depth{0}, peak{0}, rejected{0}, attempts{0}, oversized{0}, failed{0};
static std::atomic<uint32_t> lastDrain{0};
static std::atomic<const char*> stage{"setup"};

static void begin() {
  // Observed peak of 18 plus 11 rejections. Provide three more status slots.
  // Never depend on the larger contiguous allocation for a working gateway.
  slots = static_cast<Slot*>(calloc(QueueSize + 14, sizeof(Slot)));
  if (slots) capacity = QueueSize + 14;
  else slots = static_cast<Slot*>(calloc(QueueSize, sizeof(Slot)));
  if (!slots || !xQueueMutex)
    THEENGS_LOG_ERROR(F("U5 publish queue unavailable" CR));
}

static bool push(const StaticJsonDocument<JSON_MSG_BUFFER>& doc, int timeout) {
  ++attempts;
  if (!slots || !xQueueMutex || !doc.size() || doc.overflowed()) {
    ++invalid;
    ++rejected;
    return false;
  }
  if (xSemaphoreTake(xQueueMutex, pdMS_TO_TICKS(timeout)) != pdTRUE) {
    ++lockTimeout;
    ++rejected;
    return false;
  }
  const unsigned used = depth.load();
  const char* origin = doc["origin"] | "";
  const auto kind = AhrmaQueue::classify(origin, doc.containsKey("topic") && (doc["retain"] | false));
  bool accepted = false;
  if (AhrmaQueue::allows(kind, used, blePending, QueueSize, capacity)) {
    Slot& slot = slots[(head + used) % capacity];
    const size_t n = measureJson(doc);
    if (n < sizeof(slot.bytes) && serializeJson(doc, slot.bytes, sizeof(slot.bytes)) == n) {
      slot.bytes[n] = 0;
      slot.ble = kind == AhrmaQueue::Kind::Ble;
      if (slot.ble) ++blePending;
      depth = used + 1;
      if (used + 1 > peak.load())
        peak = used + 1;
      accepted = true;
    } else {
      ++oversized;
    }
  } else if (kind == AhrmaQueue::Kind::Ble) {
    ++fullBle;
  } else if (kind == AhrmaQueue::Kind::Discovery) {
    ++fullDiscovery;
  } else {
    ++fullOther;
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
  if (out.ble) --blePending;
  head = (head + 1) % capacity;
  --depth;
  xSemaphoreGive(xQueueMutex);
  lastDrain = millis();
  return true;
}
} // namespace U5Publish
