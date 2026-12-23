#pragma once
#include <stdint.h>
#include <string.h>

namespace hybrid016 {
// The original scanner loses sequence and most alarm bits. Compare only
// observable bytes. Never discard a richer local advertisement.
struct Key {
  uint8_t mac[6], temp, battery, hi, lo;
  bool same(const Key& other) const {
    return !memcmp(mac,other.mac,6) && temp==other.temp && battery==other.battery &&
           hi==other.hi && lo==other.lo;
  }
};
inline Key uartKey(const uint8_t* f) {
  Key k{};
  memcpy(k.mac,f+4,6);
  k.temp=f[14]; k.battery=f[13]; k.hi=f[11]; k.lo=f[12];
  return k;
}
inline int digit(char c) {
  if (c>='0' && c<='9') return c-'0';
  if (c>='a' && c<='f') return c-'a'+10;
  if (c>='A' && c<='F') return c-'A'+10;
  return -1;
}
inline bool localKey(Key& k,const char* id,const char* format,unsigned temp,unsigned flags,unsigned weight) {
  if (!id || !format || strlen(id)!=17 || temp>255 || flags>255 || weight>65535 ||
      (strcmp(format,"epicdrive_00") && strcmp(format,"pallet_03") && strcmp(format,"proteus_22"))) return false;
  for (unsigned i=0;i<6;i++) {
    int a=digit(id[3*i]), b=digit(id[3*i+1]);
    if (a<0 || b<0 || (i<5 && id[3*i+2]!=':')) return false;
    k.mac[i]=uint8_t(a*16+b);
  }
  k.temp=temp; k.battery=(flags&8)?10:100; k.hi=weight>>8; k.lo=weight;
  return true;
}
struct Filter {
  static constexpr uint32_t interval=5000;
  struct Pending { uint8_t bytes[16]; uint32_t at, seq; bool active; };
  struct Recent { Key key; uint32_t at; bool active; };
  Pending pending[24]{};
  Recent recent[48]{};
  unsigned next=0;
  uint32_t suppressed=0, full=0, expired=0;
  void remember(const Key& k,uint32_t now) {
    recent[next]={k,now,true};
    next=(next+1)%48;
  }
  void local(const Key& k,uint32_t now) {
    remember(k,now);
    for (auto& p:pending)
      if (p.active && now-p.at<=interval && k.same(uartKey(p.bytes))) {
        p.active=false; ++suppressed;
      }
  }
  void receive(const uint8_t* f,uint32_t now,uint32_t seq) {
    Key k=uartKey(f);
    for (auto& r:recent) {
      if (now-r.at>interval) r.active=false;
      if (r.active && k.same(r.key)) { ++suppressed; return; }
    }
    Pending* slot=nullptr;
    for (auto& p:pending) {
      if (!p.active) { slot=&p; continue; }
      if (now-p.at<=interval && k.same(uartKey(p.bytes))) { ++suppressed; return; }
    }
    if (!slot) { ++full; return; }
    memcpy(slot->bytes,f,16);
    slot->at=now; slot->seq=seq; slot->active=true;
  }
  Pending* due(uint32_t now) {
    for (auto& r:recent) if (now-r.at>interval) r.active=false;
    for (auto& p:pending) {
      if (!p.active) continue;
      if (now-p.at>10000) { ++expired; p.active=false; continue; }
      if (now-p.at>interval) return &p;
    }
    return nullptr;
  }
};
struct Ack {
  bool known=false, blocked=false, attempted=false;
  uint32_t last=0, sent=0, failures=0;
  void version(const uint8_t* f) {
    if (memcmp(f+4,"1.4",3)) blocked=true;
    else known=true;
  }
  bool take(uint32_t now,bool online,bool isVersion) {
    if (!online || blocked || !known || failures ||
        (attempted && now-last < (isVersion?60000u:600000u))) return false;
    attempted=true; last=now; return true;
  }
};
}
