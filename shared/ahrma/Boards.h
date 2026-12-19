#pragma once
#include <stdint.h>
#include <string.h>

namespace ahrma {
struct Board {
  uint8_t u5[6], u6[6];
};

// Add a pair only after checking both eFuse identities and the V2.1 pinout.
constexpr Board approvedBoards[] = {
    {{0x34,0x86,0x5d,0x22,0x08,0x48}, {0x78,0xe3,0x6d,0x5c,0x63,0x28}},
};

template <size_t N>
inline bool approvedRole(const Board (&boards)[N], const uint8_t* mac, bool scanner) {
  if (!mac || (mac[0] & 1)) return false;
  unsigned matches = 0;
  bool correctRole = false;
  for (const auto& board : boards) {
    const bool u5 = !memcmp(mac, board.u5, 6);
    const bool u6 = !memcmp(mac, board.u6, 6);
    matches += unsigned(u5) + unsigned(u6);
    correctRole |= scanner ? u6 : u5;
  }
  return matches == 1 && correctRole;
}
} // namespace ahrma
