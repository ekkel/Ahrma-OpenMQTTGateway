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

  uint8_t payload[packetSize]{};
  Info info;
  info.pack(payload, Kind::Start);
  wire::Encoder tx;
  wire::Receiver rx;
  wire::Frame f{};
  size_t n = tx.encode(static_cast<wire::Type>(Kind::Start), 123, 7, payload, packetSize);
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

  static_assert(total == 64 && span == 32 && pings == 3, "bounded test plan");
  assert(!level(0) && level(1) && level(span) && !level(total));
  Matrix m;
  assert(!m.record(1,0,0,0,0));
  for (unsigned i = 0; i < total; ++i) {
    const uint8_t bits = (level(i) ? 1 : 2) | 4 | ((i & 1) ? 32 : 0);
    assert(!m.record(i,!level(i),bits,bits,bits));
    assert(m.record(i,level(i),bits,bits ^ 16,bits));
    assert(!m.record(i,level(i),bits,bits,bits));
  }
  assert(m.samples == 64 && !m.record(total,0,0,0,0));
  for (unsigned row = 0; row < 2; ++row) {
    assert(!strcmp(m.result(row,0), "candidate"));
    assert(!strcmp(m.result(row,1), "inverse_candidate"));
    assert(!strcmp(m.result(row,2), "high"));
    assert(!strcmp(m.result(row,3), "low"));
    assert(!strcmp(m.result(row,4), "unstable"));
    assert(!strcmp(m.result(row,5), "inconclusive"));
    m.rows[row][1].seen[0] ^= 1;
    assert(!strcmp(m.result(row,0), "not_repeatable"));
  }

  // Reproduce the boundary observed on 009 without assuming its cause.
  Matrix partial;
  assert(partial.record(0,0,0,0,0));
  info.error = Error::Level;
  info.local = 0;
  info.elapsed = 6;
  info.slots = 3;
  info.stage = Kind::Skip;
  assert(!partial.skip(1,info));
  info.released = true;
  info.pack(payload, Kind::Skip);
  f.type = static_cast<wire::Type>(Kind::Skip);
  f.payload = payload;
  f.length = packetSize;
  assert(matches(f,Kind::Skip,123,7));
  Info copy;
  copy.unpack(f.payload);
  assert(copy.released && copy.local == 0 && copy.elapsed == 6 && copy.slots == 3);
  assert(copy.stage == Kind::Skip && copy.error == Error::Level);
  payload[0] = 'H';
  assert(!matches(f,Kind::Skip,123,7));
  for (unsigned i = 0; i <= unsigned(Error::Timeout); ++i) {
    info.error = Error(i);
    if (info.error != Error::Level) assert(!partial.skip(1,info));
    assert(strcmp(errorName(info.error),"unknown"));
  }
  assert(!partial.skip(2,copy));
  copy.local = 1;
  assert(!partial.skip(1,copy));
  copy.local = 0;
  assert(partial.skip(1,copy) && partial.next == span);
  assert(!partial.skip(1,copy));
  for (unsigned i = span; i < total; ++i)
    assert(partial.record(i,level(i),level(i),level(i),level(i)));
  assert(partial.samples == 33);
  assert(!strcmp(partial.result(0,0),"incomplete"));
  assert(!strcmp(partial.result(1,0),"candidate"));
  assert(!partial.skip(total,copy));
}
