#pragma once
#include <stdint.h>

namespace U5Publish {
struct Timing {
  uint32_t wait = 0, loopGap = 0, mqttLoop = 0, mqttPub = 0;
  uint32_t webLoop = 0, webPub = 0, ota = 0;

  void observe(uint32_t& peak, uint32_t start, uint32_t end) {
    const uint32_t elapsed = end - start;
    if (elapsed > peak) peak = elapsed;
  }
};
} // namespace U5Publish
