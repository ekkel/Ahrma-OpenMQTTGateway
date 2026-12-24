#pragma once

// U5 only. Many producers, one consumer (loop). Allocate the slots once,
// after BT memory reclamation. No per-message string or queue-node allocation.
#include <atomic>
#ifdef AHRMA_HYBRID_017
#include <new>
#include "../shared/ahrma/Packed017.h"
#endif
#include "AhrmaQueuePolicy.h"
#ifdef AHRMA_QUEUE_TIMING
#include "AhrmaTiming.h"
#endif
namespace U5Publish {
static_assert(QueueSize > 2, "Reserve space for gateway status");
#ifdef AHRMA_QUEUE_TIMING
static constexpr bool expanded = true;
static std::atomic<uint32_t> lastBleReject{0};
static Timing timing; // Only the loop task updates or reads interval maxima.
#else
static constexpr bool expanded = false;
#endif
struct Slot {
#ifdef AHRMA_QUEUE_TIMING
  uint32_t queuedAt;
#endif
  bool ble;
  char bytes[JSON_MSG_BUFFER_MAX + 1];
};
#ifdef AHRMA_HYBRID_017
// WiFi and NimBLE share internal DRAM. Keep the 32-entry policy without
// reserving a maximum-size JSON buffer for each entry.
constexpr size_t packedSize = 10240;
struct Entry { uint32_t queuedAt; uint16_t length; bool ble; };
struct Storage {
  ahrma::Packed017<packedSize> pool;
  Entry entries[QueueSize+14];
  char scratch[JSON_MSG_BUFFER_MAX+1];
};
static Storage* slots;
static std::atomic<unsigned> bytePeak{0}, byteRejected{0};
#else
static Slot* slots;
#endif
static size_t head;
static unsigned capacity = QueueSize;
static unsigned blePending; // Guarded by xQueueMutex.
static std::atomic<unsigned> fullBle{0}, fullDiscovery{0}, fullOther{0}, invalid{0}, lockTimeout{0}, connects{0};
static std::atomic<unsigned> depth{0}, peak{0}, rejected{0}, attempts{0}, oversized{0}, failed{0};
static std::atomic<uint32_t> lastDrain{0};
static std::atomic<const char*> stage{"setup"};

static void begin() {
#ifdef AHRMA_HYBRID_017
  capacity = QueueSize+14;
  static_assert(JSON_MSG_BUFFER_MAX < 65535, "Packed length includes NUL");
  slots = new (std::nothrow) Storage{};
#else
  // Observed peak of 18 plus 11 rejections. Provide three more status slots.
  // Never depend on the larger contiguous allocation for a working gateway.
  slots = static_cast<Slot*>(calloc(QueueSize + 14, sizeof(Slot)));
  if (slots) capacity = QueueSize + 14;
  else slots = static_cast<Slot*>(calloc(QueueSize, sizeof(Slot)));
#endif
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
  if (AhrmaQueue::allows(kind, used, blePending, QueueSize, capacity, expanded)) {
#ifdef AHRMA_HYBRID_017
    auto& slot = slots->entries[(head+used)%capacity];
    auto& pool = slots->pool;
    const size_t n = measureJson(doc);
    const size_t reserve = kind == AhrmaQueue::Kind::Status ? 0 : 1536;
    if (n>JSON_MSG_BUFFER_MAX) {
      ++oversized;
      xSemaphoreGive(xQueueMutex);
      ++rejected;
      return false;
    }
    if (!pool.fits(n+1,reserve)) {
      ++byteRejected;
      if (kind==AhrmaQueue::Kind::Ble) { ++fullBle; lastBleReject=millis(); }
      else if (kind==AhrmaQueue::Kind::Discovery) ++fullDiscovery;
      else ++fullOther;
      xSemaphoreGive(xQueueMutex);
      ++rejected;
      return false;
    }
    if (serializeJson(doc,slots->scratch,sizeof(slots->scratch))==n) {
      slots->scratch[n]=0;
      slot.length=n+1;
      pool.append(slots->scratch,slot.length);
      if (pool.used>bytePeak.load()) bytePeak=pool.used;
#else
    Slot& slot = slots[(head + used) % capacity];
    const size_t n = measureJson(doc);
    if (n < sizeof(slot.bytes) && serializeJson(doc, slot.bytes, sizeof(slot.bytes)) == n) {
      slot.bytes[n] = 0;
#endif
#ifdef AHRMA_QUEUE_TIMING
      slot.queuedAt = millis();
#endif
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
#ifdef AHRMA_QUEUE_TIMING
    lastBleReject = millis();
#endif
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
#ifdef AHRMA_HYBRID_017
  const auto& entry=slots->entries[head];
  out.queuedAt=entry.queuedAt;
  out.ble=entry.ble;
  slots->pool.take(out.bytes,entry.length);
#else
  out = slots[head];
#endif
  if (out.ble) --blePending;
  head = (head + 1) % capacity;
  --depth;
  xSemaphoreGive(xQueueMutex);
  lastDrain = millis();
#ifdef AHRMA_QUEUE_TIMING
  timing.observe(timing.wait, out.queuedAt, lastDrain.load());
#endif
  return true;
}
} // namespace U5Publish
