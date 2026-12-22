#pragma once
#include <stdint.h>
#include <string.h>

namespace listen013 {
// Only input-only ESP32 pads. Repeat the reference before each sweep.
constexpr int pins[] = {35, 34, 36, 39, 35, 34, 36, 39};
constexpr unsigned windows = sizeof(pins)/sizeof(*pins);
struct Counts {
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
      if (sum != ch) continue;
      if (len == 5) ++versions;
      else ++sensors;
      used = 0;
      return;
    }
  }
};
}
