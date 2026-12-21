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
constexpr unsigned width = 16, columns = 6;
constexpr uint16_t patterns[] = {0x59a6, 0x96a5};
constexpr unsigned leaseMs = 250;
constexpr unsigned repeats = 2, span = width * repeats, total = span * 2, pings = 3;
enum class Kind : uint8_t { Ready = 0x91, Start, Sample, Ack, Done, Fault, Ping, Pong, Skip, Resume };
enum class Error : uint8_t {
  Ok, Release, Pull, SettleTimeout, Level, Drift, Tx, Read, Frame, Reply, Timeout
};
inline const char* errorName(Error e) {
  const char* names[] = {"ok","release","pull_setup","settle_timeout","level_mismatch",
                         "level_changed","uart_tx","uart_read","invalid_frame","wrong_reply","ack_timeout"};
  return unsigned(e) < sizeof(names)/sizeof(*names) ? names[unsigned(e)] : "unknown";
}
inline bool level(unsigned step) {
  return step < total && ((patterns[step / span] >> (step % width)) & 1);
}
inline bool expired(uint32_t now, uint32_t start) {
  return uint32_t(now - start) >= leaseMs;
}
inline bool fromU5(Kind k) {
  return k == Kind::Start || k == Kind::Ack || k == Kind::Pong || k == Kind::Resume;
}
// Versioned fixed format. U5 never supplies a pin, bias or duration.
constexpr size_t packetSize = 20;
struct Info {
  Error error = Error::Ok;
  uint8_t local = 2, idle = 0, varying = 0, slots = 0;
  uint16_t rtt = 0, elapsed = 0;
  bool released = false;
  Kind stage = Kind::Ready;
  void pack(uint8_t* d, Kind k) const {
    memcpy(d, "D91", 3);
    memcpy(d+3, fromU5(k) ? pair009.u5 : pair009.u6, 6);
    d[9] = uint8_t(error);
    d[10] = local;
    d[11] = idle;
    d[12] = varying;
    d[13] = slots;
    wire::put(d+14, rtt, 2);
    wire::put(d+16, elapsed, 2);
    d[18] = released;
    d[19] = uint8_t(stage);
  }
  void unpack(const uint8_t* d) {
    error = Error(d[9]);
    local = d[10];
    idle = d[11];
    varying = d[12];
    slots = d[13];
    rtt = wire::get(d+14, 2);
    elapsed = wire::get(d+16, 2);
    released = d[18] == 1;
    stage = Kind(d[19]);
  }
};
inline bool matches(const wire::Frame& f, Kind k, uint64_t session, uint32_t seq) {
  const auto d = f.payload;
  return session && f.session == session && f.sequence == seq &&
         uint8_t(f.type) == uint8_t(k) && f.length == packetSize && d &&
         !memcmp(d, "D91", 3) && !memcmp(d+3, fromU5(k) ? pair009.u5 : pair009.u6, 6) &&
         d[9] <= uint8_t(Error::Timeout) && d[10] <= 2 && d[11] < 4 &&
         d[12] < 4 && d[13] < 4 && d[18] <= 1 &&
         (k != Kind::Skip || d[19] == uint8_t(Kind::Skip)) &&
         (k != Kind::Sample || (d[19] == uint8_t(Kind::Sample) && !d[18])) &&
         (k != Kind::Ping || d[19] == uint8_t(Kind::Ping)) &&
         ((k == Kind::Fault || k == Kind::Skip) == (d[9] != 0));
}
struct Row {
  uint16_t seen[columns]{}, noisy[columns]{}, local = 0;
  unsigned count = 0;
  void record(bool high, uint8_t a, uint8_t b, uint8_t c) {
    const uint16_t mask = uint16_t(1u << count++);
    if (high) local |= mask;
    for (unsigned i = 0; i < columns; ++i) {
      if (a & (1u << i)) seen[i] |= mask;
      if (((a ^ b) | (a ^ c)) & (1u << i)) noisy[i] |= mask;
    }
  }
};
struct Matrix {
  Row rows[2][repeats]{};
  bool skipped[2]{};
  unsigned next = 0, samples = 0;
  bool record(unsigned step, uint8_t local, uint8_t a, uint8_t b, uint8_t c) {
    if (step != next || step >= total || local != unsigned(level(step))) return false;
    rows[step/span][step%span/width].record(local, a, b, c);
    ++next;
    ++samples;
    return true;
  }
  bool skip(unsigned step, const Info& info) {
    if (step != next || step >= total || !info.released || info.error != Error::Level ||
        info.local > 1 || info.local == unsigned(level(step))) return false;
    skipped[step/span] = true;
    next = (step/span+1)*span;
    return true;
  }
  const char* result(unsigned row, unsigned col) const {
    if (row >= 2 || col >= columns || skipped[row]) return "incomplete";
    const auto& a = rows[row][0];
    const auto& b = rows[row][1];
    if (a.count != width || b.count != width) return "incomplete";
    if (a.noisy[col] || b.noisy[col]) return "unstable";
    const auto value = a.seen[col];
    if (value != b.seen[col]) return "not_repeatable";
    if (value == patterns[row]) return "candidate";
    if (value == uint16_t(~patterns[row])) return "inverse_candidate";
    return value == 0 ? "low" : value == 0xffff ? "high" : "inconclusive";
  }
};
} // namespace discovery009
