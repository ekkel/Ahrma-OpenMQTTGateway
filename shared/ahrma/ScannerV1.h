#pragma once
#include "UartV1.h"

namespace ahrma {
namespace v1 {
constexpr size_t HelloSize = 30, ReplySize = 14, StatusSize = 45;
constexpr uint32_t ScanCaps = LegacyScan | ActiveScan;

inline void hello(uint8_t (&p)[HelloSize], uint16_t resetReason,
                  const uint8_t (&build)[20], uint8_t slot, uint8_t selfTest) {
  p[0] = 6;
  p[1] = BoardV21;
  put(p + 2, ScanCaps, 4);
  put(p + 6, resetReason, 2);
  memcpy(p + 8, build, 20);
  p[28] = slot;
  p[29] = selfTest;
}

inline bool scannerHello(const Frame& f) {
  return f.type == Type::Hello && f.length == HelloSize && f.payload[0] == 6 &&
         f.payload[1] == BoardV21 && (get(f.payload + 2, 4) & ScanCaps) == ScanCaps &&
         f.payload[28] <= 1 && f.payload[29] == 0;
}

inline bool makeReply(const Frame& f, uint64_t bootId, uint8_t (&p)[ReplySize]) {
  if (!scannerHello(f) || !bootId)
    return false;
  p[0] = 5;
  p[1] = BoardV21;
  put(p + 2, bootId, 8);
  put(p + 10, ScanCaps, 4);
  return true;
}

inline bool scannerReply(const Frame& f, uint64_t session) {
  return f.type == Type::HelloAck && f.session == session && f.length == ReplySize &&
         f.payload[0] == 5 && f.payload[1] == BoardV21 && get(f.payload + 2, 8) &&
         get(f.payload + 10, 4) == ScanCaps;
}

struct Health {
  uint8_t mode;
  uint32_t uptime, heap, minHeap;
  uint16_t depth, peak;
  uint32_t received, sent, dropped, unsupported, scanErrors, uartErrors, restarts;

  void pack(uint8_t (&p)[StatusSize]) const {
    p[0] = mode;
    put(p + 1, uptime, 4);
    put(p + 5, heap, 4);
    put(p + 9, minHeap, 4);
    put(p + 13, depth, 2);
    put(p + 15, peak, 2);
    const uint32_t counts[] = {received, sent, dropped, unsupported, scanErrors, uartErrors, restarts};
    for (size_t i = 0; i < 7; ++i)
      put(p + 17 + 4 * i, counts[i], 4);
  }
};
inline bool unpackStatus(const Frame& f, uint64_t session, Health& h) {
  if (f.type != Type::Status || f.session != session || f.length != StatusSize || f.payload[0] > 3)
    return false;
  const uint8_t* p = f.payload;
  h.mode = p[0];
  h.uptime = get(p + 1, 4);
  h.heap = get(p + 5, 4);
  h.minHeap = get(p + 9, 4);
  h.depth = get(p + 13, 2);
  h.peak = get(p + 15, 2);
  h.received = get(p + 17, 4);
  h.sent = get(p + 21, 4);
  h.dropped = get(p + 25, 4);
  h.unsupported = get(p + 29, 4);
  h.scanErrors = get(p + 33, 4);
  h.uartErrors = get(p + 37, 4);
  h.restarts = get(p + 41, 4);
  return true;
}
} // namespace v1
} // namespace ahrma
