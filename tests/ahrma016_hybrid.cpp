#include "../shared/ahrma/Hybrid016.h"
#include <cassert>
using namespace hybrid016;

int main() {
  const uint8_t version[] = {255,255,5,127,'1','.','4',23};
  const uint8_t other[] = {255,255,5,127,'1','.','5',24};
  Ack ack;
  assert(!ack.take(0,true,false));
  ack.version(version);
  assert(!ack.take(0,false,true));
  assert(ack.take(0,true,true));
  assert(!ack.take(59999,true,true));
  assert(ack.take(60000,true,true));
  assert(!ack.take(659999,true,false));
  assert(ack.take(660000,true,false));
  ack.failures++;
  assert(!ack.take(1300000,true,false));
  Ack unknown;
  unknown.version(other);
  unknown.version(version);
  assert(!unknown.take(0,true,true));

  uint8_t f[16] = {255,255,13,4,0xa0,2,3,4,5,6,71,0,0,100,244,0};
  Key k{};
  assert(!localKey(k,"bad","epicdrive_00",244,0,0));
  assert(localKey(k,"a0:02:03:04:05:06","epicdrive_00",244,7,0));
  assert(k.same(uartKey(f)));
  Filter filter;
  filter.receive(f,100,1);
  f[10]++;
  filter.receive(f,200,2);
  assert(filter.suppressed==1);
  filter.local(k,5100);
  assert(!filter.due(5101) && filter.suppressed==2);
  filter.receive(f,10100,3);
  assert(filter.suppressed==3);
  f[13]=10;
  filter.receive(f,10100,4);
  f[14]++;
  filter.receive(f,10101,5);
  assert(!filter.due(15100));
  auto* p=filter.due(15101);
  assert(p && p->seq==4 && p->bytes[14]==244);
  p->active=false;
  assert(filter.due(15102)->seq==5);
  assert(!filter.due(20102) && filter.expired==1);
  f[11]=0x12; f[12]=0x34;
  assert(localKey(k,"A0:02:03:04:05:06","pallet_03",245,8,0x1234));
  assert(k.same(uartKey(f)));
  Filter wrap;
  wrap.receive(f,UINT32_MAX-2000,6);
  assert(!wrap.due(2999) && wrap.due(3000));
  Filter burst;
  for (unsigned i=0;i<25;i++) {
    f[9]=i;
    burst.receive(f,0,i);
  }
  assert(burst.full==1);
}
