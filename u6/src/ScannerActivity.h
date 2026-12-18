#pragma once
#include <stdint.h>

namespace ahrma {
namespace u6 {

// Owned by loop(). Count complete ADV writes only, never control frames.
class ScannerActivity {
  uint32_t pulseAt = 0, bucketAt = 0, busyAt = 0;
  bool pulse = false, busy = false;
  uint8_t count = 0;

 public:
  void tick(uint32_t now) {
    if (now - bucketAt >= 1000) {
      bucketAt = now;
      count = 0;
    }
    if (now - busyAt >= 3000) busy = false;
    if (now - pulseAt >= 250) pulse = false;
  }

  void sent(uint32_t now) {
    tick(now);
    if (!pulse) {
      pulse = true;
      pulseAt = now;
    }
    if (count < 8) ++count;
    if (count == 8) {
      busy = true;
      busyAt = now;
    }
  }

  bool loaded() const { return busy; }

  bool lit(uint32_t now, bool scanning, bool linked) const {
    if (!scanning) return (now / 125) % 2 == 0;
    if (!linked) return (now / 500) % 2 == 0;
    return !pulse || now - pulseAt >= 50;
  }
};
} // namespace u6
} // namespace ahrma
