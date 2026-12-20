#include <cassert>
#include <stdint.h>
#include "../main/AhrmaQueuePolicy.h"
#include "../main/AhrmaTiming.h"

int main() {
  using namespace AhrmaQueue;
  assert(bleLimit(18, 32, true) == 29);
  assert(bleLimit(18, 18, true) == 16);
  assert(bleLimit(18, 32, false) == 16);
  for (unsigned n = 0; n < 32; ++n) {
    assert(allows(Kind::Ble, n, n, 18, 32, true) == (n < 29));
    assert(allows(Kind::Ble, n, 0, 18, 32, true) == (n < 29));
    assert(allows(Kind::Status, n, 0, 18, 32, true));
    assert(allows(Kind::Ble, n, n, 18, 18, true) == (n < 16));
  }
  assert(!allows(Kind::Status, 32, 0, 18, 32, true));
  assert(classify("/U5toMQTT/timing", false) == Kind::Other);
  U5Publish::Timing t;
  t.observe(t.wait, 0xfffffffeu, 3);
  t.observe(t.wait, 0, 1);
  assert(t.wait == 5 && t.loopGap == 0);
  t = U5Publish::Timing{};
  assert(t.wait == 0);
}
