#pragma once
#include "UartV1.h"
#include "Boards.h"

namespace discovery009 {
namespace wire = ahrma::v1;
// Pin the pair independently of future additions or reordering of the fleet table.
constexpr ahrma::Board pair009 = {
    {0x34,0x86,0x5d,0x22,0x08,0x48}, {0x78,0xe3,0x6d,0x5c,0x63,0x28}};
inline bool identity(const uint8_t* mac, bool scanner) {
  const auto& board = pair009;
  return ahrma::approvedRole(ahrma::approvedBoards, mac, scanner) &&
         !memcmp(mac, scanner ? board.u6 : board.u5, 6);
}
constexpr int sources[] = {3, 1}; // J7 RXD, TXD. No BOOT or reset.
constexpr int inputs[] = {4, 32, 33, 34, 36, 39};
constexpr unsigned width = 16, steps = 2 * width, columns = 6;
constexpr uint16_t patterns[] = {0x59a6, 0x96a5};
constexpr unsigned leaseMs = 250;
enum class Kind : uint8_t { Ready = 0x91, Start, Sample, Ack, Done, Fault };
inline bool level(unsigned step) {
  return step < steps && ((patterns[step / width] >> (step % width)) & 1);
}
inline bool expired(uint32_t now, uint32_t start) {
  return uint32_t(now - start) >= leaseMs;
}
// No pin number, voltage, duration or user payload accepted from the wire.
inline bool matches(const wire::Frame& f, Kind k, uint64_t session, uint32_t seq) {
  return session && f.session == session && f.sequence == seq &&
         uint8_t(f.type) == uint8_t(k) && f.length == 9 && f.payload &&
         !memcmp(f.payload, "HD9", 3) &&
         !memcmp(f.payload + 3, k == Kind::Start || k == Kind::Ack ?
            pair009.u5 : pair009.u6, 6);
}
struct Matrix {
  uint16_t seen[2][columns]{};
  uint16_t noisy[2][columns]{};
  unsigned next = 0;
  bool record(unsigned step, uint8_t a, uint8_t b, uint8_t c) {
    if (step != next || step >= steps) return false;
    const unsigned row = step / width;
    const uint16_t mask = uint16_t(1u << (step % width));
    for (unsigned i = 0; i < columns; ++i) {
      if (a & (1u << i)) seen[row][i] |= mask;
      if (((a ^ b) | (a ^ c)) & (1u << i)) noisy[row][i] |= mask;
    }
    ++next;
    return true;
  }
  const char* result(unsigned row, unsigned col) const {
    if (next != steps || row >= 2 || col >= columns) return "incomplete";
    if (noisy[row][col]) return "unstable";
    const auto value = seen[row][col];
    if (value == patterns[row]) return "candidate";
    if (value == uint16_t(~patterns[row])) return "inverse_candidate";
    return value == 0 ? "low" : value == 0xffff ? "high" : "inconclusive";
  }
};
} // namespace discovery009
