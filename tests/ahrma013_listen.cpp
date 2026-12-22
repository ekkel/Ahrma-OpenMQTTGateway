#include "../shared/ahrma/Listen013.h"
#include <cassert>
int main() {
  using namespace listen013;
  for (int p : pins) assert(p==34 || p==35 || p==36 || p==39);
  Counts c;
  const uint8_t v[] = {255,255,5,127,'1','.','4',0x17};
  for (unsigned i=0; i<100; ++i) c.feed(255);
  for (auto x : v) c.feed(x);
  assert(c.versions==1 && !c.sensors);
  const uint8_t f[] = {255,255,13,4,0,0,0,0,0,0,0,0,0,0,0,17};
  for (auto x : f) c.feed(x);
  for (unsigned i=0; i<sizeof(f); ++i) c.feed(i==5 ? 1 : f[i]);
  assert(c.sensors==1);
  for (char ch : "Name: AH, Address: 00, manufacturer data: 00,") c.feed(ch);
  assert(c.names==1 && c.fields==1);
  c=Counts{};
  for (char ch : "Address: unrelated debug text") c.feed(ch);
  assert(!c.names && !c.fields && !c.sensors && !c.versions);
}
