#include "../shared/ahrma/Listen013.h"
#include <cassert>
#include <initializer_list>
int main() {
  using namespace listen013;
  constexpr int expected[] = {35,34,36,39,4,32,33};
  assert(windows == 14);
  for (unsigned i=0; i<windows; ++i) assert(pins[i]==expected[i%7]);
  Levels levels;
  for (bool v : {true,true,false,true,false}) levels.sample(v);
  assert(levels.samples==5 && levels.high==3 && levels.changes==3);
  Counts rom;
  for (char ch : "rst:0x1,boot:0x3 waiting for download") rom.feed(ch);
  assert(rom.resets==1 && rom.boots==1 && rom.downloads==1);
  assert(!rom.versions && !rom.sensors);
  Counts c;
  const uint8_t v[] = {255,255,5,127,'1','.','4',0x17};
  for (unsigned i=0; i<100; ++i) c.feed(255);
  for (auto x : v) c.feed(x);
  assert(c.versions==1 && c.version14==1 && !c.sensors);
  const uint8_t f[] = {255,255,13,4,0,0,0,0,0,0,0,0,0,0,0,17};
  for (auto x : f) c.feed(x);
  for (unsigned i=0; i<sizeof(f); ++i) c.feed(i==5 ? 1 : f[i]);
  assert(c.sensors==1 && c.badSums==1);
  for (char ch : "Name: AH, Address: 00, manufacturer data: 00,") c.feed(ch);
  assert(c.names==1 && c.fields==1);
  c=Counts{};
  for (char ch : "Address: unrelated debug text") c.feed(ch);
  assert(!c.names && !c.fields && !c.sensors && !c.versions);
}
