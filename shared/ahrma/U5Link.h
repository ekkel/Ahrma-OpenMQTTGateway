#pragma once
#include "ScannerV1.h"

namespace ahrma {
namespace v1 {
enum class Decision { Ignore, Candidate, Reply, Status, Observation, Invalid };
enum class State { Waiting, Starting, Online, Degraded, Offline, Fault };

// Single owner: the UART reader. No clocks, peripherals or allocation here.
class U5Link {
  uint64_t candidate = 0;
  uint8_t identity[HelloSize]{};
  uint32_t candidateAt = 0, candidateSeq = 0, lastSeq = 0, lastStatus = 0;
  bool seenStatus = false;

  static bool newer(uint32_t value, uint32_t previous) {
    const uint32_t distance = value - previous;
    return distance != 0 && distance < 0x80000000u;
  }

public:
  uint64_t session = 0;
  uint32_t gaps = 0, duplicates = 0, sessions = 0;
  Health health{};
  uint16_t resetReason = 0;
  uint8_t slot = 0, build[20]{};

  uint32_t age(uint32_t now) const { return now - lastStatus; }
  State state(uint32_t now) const {
    if (!session)
      return State::Waiting;
    if (age(now) >= 30000)
      return State::Offline;
    if (age(now) >= 15000)
      return State::Degraded;
    if (!seenStatus || health.mode == 0)
      return State::Starting;
    return health.mode == 1 ? State::Online : State::Fault;
  }

  Decision accept(const Frame& f, uint32_t now, Observation& out) {
    if (!f.session)
      return Decision::Invalid;
    if (f.type == Type::Hello && !scannerHello(f))
      return Decision::Invalid;
    if (session != f.session) {
      if (f.type != Type::Hello)
        return Decision::Ignore;
      if (candidate != f.session || now - candidateAt > 40000 ||
          memcmp(identity, f.payload, HelloSize)) {
        candidate = f.session;
        candidateAt = now;
        candidateSeq = f.sequence;
        memcpy(identity, f.payload, HelloSize);
        return Decision::Candidate;
      }
      if (!newer(f.sequence, candidateSeq)) {
        ++duplicates;
        return Decision::Ignore;
      }
      session = candidate;
      candidate = 0;
      ++sessions;
      lastSeq = f.sequence;
      lastStatus = now;
      seenStatus = false;
      health = {};
      resetReason = get(identity + 6, 2);
      memcpy(build, identity + 8, sizeof(build));
      slot = identity[28];
      return Decision::Reply;
    }
    if (!newer(f.sequence, lastSeq)) {
      ++duplicates;
      return Decision::Ignore;
    }
    gaps += f.sequence - lastSeq - 1;
    lastSeq = f.sequence;
    if (f.type == Type::Hello) {
      if (get(f.payload + 6, 2) != resetReason || f.payload[28] != slot ||
          memcmp(f.payload + 8, build, sizeof(build)))
        return Decision::Invalid;
      return Decision::Reply;
    }
    if (f.type == Type::Status) {
      if (!unpackStatus(f, session, health))
        return Decision::Invalid;
      seenStatus = true;
      lastStatus = now;
      return Decision::Status;
    }
    if (f.type == Type::Adv && state(now) != State::Offline)
      return unpackAdv(f.payload, f.length, out) ? Decision::Observation : Decision::Invalid;
    return Decision::Invalid;
  }
};
} // namespace v1
} // namespace ahrma
