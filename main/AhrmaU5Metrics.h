#pragma once
#include <stdint.h>

namespace AhrmaU5 {
// Single writer: decodeTask. Unsigned subtraction tolerates timer rollover.
struct Timing {
  uint64_t total = 0;
  uint32_t count = 0, peak = 0;
  void add(uint32_t value) {
    total += value;
    ++count;
    if (value > peak) peak = value;
  }
  uint32_t mean() const { return count ? total / count : 0; }
};

struct Window {
  Timing waitMs, processUs, decoderUs, maintenanceUs, enqueueUs;
  uint32_t expired = 0, maxDepth = 0;
#ifdef AHRMA_U5_INDEX
  uint32_t examined = 0, parsed = 0, hits = 0, failures = 0, direct = 0;
  uint64_t selectUs = 0, parseUs = 0, matchUs = 0, extractUs = 0, directUs = 0;
#endif
};

template<typename Doc>
inline void fillPerformance(Doc& doc, const Window& metrics, uint32_t now) {
  doc["origin"] = "/U5toMQTT/performance";
  doc["uptime_ms"] = now;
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
}

struct Maintenance {
  uint32_t last = 0;
  bool due(uint32_t now) {
    if (now - last < 250) return false;
    last = now;
    return true;
  }
};

// Fixed memory, model ID is checked even when two models share a slot.
class TrackerCache {
  struct Entry {
    int model;
    bool valid, tracker;
  };
  Entry entries[32]{};
 public:
  template <typename Lookup>
  bool tracker(int model, Lookup lookup) {
    Entry& e = entries[static_cast<unsigned>(model) % 32];
    if (!e.valid || e.model != model)
      e = {model, true, lookup(model)};
    return e.tracker;
  }
};
} // namespace AhrmaU5
