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
