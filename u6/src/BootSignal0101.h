#pragma once
#include <stdint.h>

namespace ahrma {
namespace u6 {
// One visual identification per boot. Never delay UART or scanner work.
class BootSignal0101 {
  uint32_t start = 0;
  bool started = false, done = false;

 public:
  bool lit(uint32_t now, bool ready, bool normal) {
    if (done) return normal;
    if (!ready) {
      if (started) done = true; // Show the normal fault indication immediately.
      return normal;
    }
    if (!started) {
      started = true;
      start = now;
    }
    const uint32_t elapsed = now - start;
    if (elapsed >= 1400) {
      done = true;
      return normal;
    }
    // 200 ms dark, then three 200 ms pulses, each followed by 200 ms dark.
    return (elapsed / 200) % 2 == 1;
  }
};
} // namespace u6
} // namespace ahrma
