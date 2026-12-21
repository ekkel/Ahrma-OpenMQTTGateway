#include <initializer_list>
#include "../shared/ahrma/Update010.h"
#include <cassert>
#include "../u6/src/BootSignal0101.h"

int main() {
  using namespace update010;
  ahrma::u6::BootSignal0101 signal;
  assert(signal.lit(0, false, true));
  const uint32_t start = 0xffffff00u;
  for (uint32_t t = 0; t < 1400; ++t) {
    const bool pulse = (t >= 200 && t < 400) || (t >= 600 && t < 800) ||
                       (t >= 1000 && t < 1200);
    assert(signal.lit(start+t, true, !pulse) == pulse);
  }
  assert(signal.lit(start+1400, true, true));
  assert(!signal.lit(2000, false, false));
  assert(signal.lit(3000, true, true)); // No replay on reconnection.
  ahrma::u6::BootSignal0101 interrupted;
  assert(!interrupted.lit(0, true, true));
  assert(!interrupted.lit(250, false, false));
  assert(!interrupted.lit(251, true, false));
  uint8_t p[wire::MaxPayload+1]{};
  assert(valid(p,1) && !valid(p,2) && !valid(nullptr,0));
  for (auto op : {Begin, Activate, Restore}) {
    p[0] = op;
    wire::put(p+17,capacity,4);
    assert(valid(p,manifest+72) && !valid(p,manifest+73));
    assert(!valid(p,manifest+7));
    wire::put(p+17,capacity+1,4);
    assert(!valid(p,manifest+72));
  }
  Transfer t;
  assert(t.block(0,chunk) == Busy);
  t.phase = Writing;
  t.touched = 0xffffff80;
  assert(!t.expired(t.touched+idleLimit-1) && t.expired(t.touched+idleLimit));
  t.size = chunk*2+9;
  assert(t.block(chunk,chunk) == Offset && t.block(0,chunk-1) == Offset);
  assert(t.block(0,chunk) == Ok);
  t.next = chunk;
  assert(t.block(0,chunk) == Ok && t.block(1,chunk) == Offset);
  assert(t.block(chunk,chunk) == Ok);
  t.next += chunk;
  assert(t.block(t.next,10) == Offset && t.block(t.next,9) == Ok);
  t.phase = Verified;
  assert(t.block(0,chunk) == Busy);
  p[0] = Data;
  wire::put(p+17,0,4);
  assert(valid(p,header+chunk) && !valid(p,header+chunk+1));
  assert(!valid(p,header));
  wire::Encoder enc;
  wire::Receiver rx;
  wire::Frame f{};
  const auto n = enc.encode(request, 42, 17, p, header+chunk);
  assert(n);
  for (size_t i = 0; i < n; ++i)
    assert(rx.feed(enc.wire[i], 100, f) ==
           (i+1 == n ? wire::Event::Complete : wire::Event::Pending));
  assert(f.type == request && f.session == 42 && f.sequence == 17 && valid(f.payload,f.length));
  enc.wire[100] ^= 1;
  for (size_t i = 0; i < n; ++i)
    assert(rx.feed(enc.wire[i], 110, f) != wire::Event::Complete);
  p[0] = Cancel;
  assert(valid(p,header));
  p[0] = Verify;
  assert(valid(p,header));
  p[0] = 0xff;
  assert(!valid(p,header));
}
