#pragma once
#include <stdint.h>
#include <string.h>

namespace listen013 {
// Original four pads plus the three observation inputs from Discovery009.
constexpr unsigned sweep = 7;
constexpr int pins[] = {35, 34, 36, 39, 4, 32, 33, 35, 34, 36, 39, 4, 32, 33};
constexpr unsigned windows = sizeof(pins)/sizeof(*pins);
static_assert(windows == 2*sweep, "need two complete sweeps");
struct Levels {
  uint32_t samples = 0, high = 0, changes = 0;
  bool previous = false;
  void sample(bool value) {
    if (samples && previous != value) ++changes;
    previous = value;
    ++samples;
    high += value;
  }
};
struct Counts {
  unsigned rstPos = 0, bootPos = 0, downloadPos = 0;
  uint32_t resets = 0, boots = 0, downloads = 0;
  uint32_t badSums = 0, version14 = 0;
  uint32_t bytes = 0, versions = 0, sensors = 0, names = 0, fields = 0;
  uint8_t frame[16] = {};
  unsigned used = 0, a = 0, b = 0;
  static bool match(const char* s, unsigned& n, uint8_t ch) {
    n = ch == s[n] ? n+1 : unsigned(ch == s[0]);
    if (s[n]) return false;
    n = 0;
    return true;
  }
  void feed(uint8_t ch) {
    ++bytes;
    resets += match("rst:0x", rstPos, ch);
    boots += match("boot:0x", bootPos, ch);
    downloads += match("waiting for download", downloadPos, ch);
    names += match("Name: AH, Address: ", a, ch);
    fields += match("manufacturer data: ", b, ch);
    if (used == sizeof(frame)) {
      memmove(frame, frame+1, sizeof(frame)-1);
      --used;
    }
    frame[used++] = ch;
    for (unsigned len = 5; len <= 13; len += 8) {
      if (used < len+3) continue;
      const uint8_t* f = frame + (used-len-3);
      if (f[0]!=255 || f[1]!=255 || f[2]!=len || f[3]!=(len==5 ? 127 : 4)) continue;
      uint8_t sum = 0;
      for (unsigned i=2; i<len+2; ++i) sum += f[i];
      if (sum != ch) { ++badSums; continue; }
      if (len == 5 && !memcmp(f+4, "1.4", 3)) ++version14;
      if (len == 5) ++versions;
      else ++sensors;
      used = 0;
      return;
    }
  }
};
}
