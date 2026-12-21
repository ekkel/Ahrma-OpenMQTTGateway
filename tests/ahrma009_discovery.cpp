#include "../shared/ahrma/Discovery009.h"
#include <cassert>

int main() {
  using namespace discovery009;
  assert(identity(pair009.u5, false) && identity(pair009.u6, true));
  assert(!identity(pair009.u5, true) && !identity(pair009.u6, false));
  const uint8_t other[6] = {2,3,4,5,6,7};
  assert(!identity(other, false) && !identity(other, true));
  assert(!expired(0x79, 0xffffff80) && expired(0x7a, 0xffffff80));
  assert(sources[0] == 3 && sources[1] == 1);
  const int allowed[] = {4,32,33,34,36,39};
  assert(sizeof(inputs) == sizeof(allowed) && !memcmp(inputs, allowed, sizeof(inputs)));

  uint8_t payload[9] = {'H','D','9'};
  memcpy(payload + 3, pair009.u5, 6);
  wire::Encoder tx;
  wire::Receiver rx;
  wire::Frame f{};
  size_t n = tx.encode(static_cast<wire::Type>(Kind::Start), 123, 7, payload, 9);
  assert(n);
  for (size_t i = 0; i < n; ++i)
    assert(rx.feed(tx.wire[i], 100, f) == (i+1 == n ? wire::Event::Complete : wire::Event::Pending));
  assert(matches(f, Kind::Start, 123, 7));
  assert(!matches(f, Kind::Start, 124, 7) && !matches(f, Kind::Start, 123, 6));
  assert(!matches(f, Kind::Sample, 123, 7));
  f.type = static_cast<wire::Type>(Kind::Ready);
  assert(!matches(f, Kind::Ready, 123, 7)); // Wrong role.
  f.type = static_cast<wire::Type>(Kind::Start);
  --f.length;
  assert(!matches(f, Kind::Start, 123, 7));

  Matrix m;
  assert(!m.record(1,0,0,0));
  for (unsigned i = 0; i < steps; ++i) {
    assert(!strcmp(m.result(0,0), "incomplete"));
    uint8_t bits = (level(i) ? 1 : 2) | 4 | ((i & 1) ? 32 : 0);
    assert(m.record(i, bits, bits ^ 16, bits));
    assert(!m.record(i, bits, bits, bits));
  }
  assert(!m.record(steps,0,0,0));
  for (unsigned row = 0; row < 2; ++row) {
    assert(!strcmp(m.result(row,0), "candidate"));
    assert(!strcmp(m.result(row,1), "inverse_candidate"));
    assert(!strcmp(m.result(row,2), "high"));
    assert(!strcmp(m.result(row,3), "low"));
    assert(!strcmp(m.result(row,4), "unstable"));
    assert(!strcmp(m.result(row,5), "inconclusive"));
  }
}
