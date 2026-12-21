#pragma once
#include "UartV1.h"

namespace update010 {
namespace wire = ahrma::v1;
constexpr auto request = static_cast<wire::Type>(0xb0);
constexpr auto response = static_cast<wire::Type>(0xb1);
constexpr uint8_t u5[] = {0x34,0x86,0x5d,0x22,0x08,0x48};
constexpr uint8_t u6[] = {0x78,0xe3,0x6d,0x5c,0x63,0x28};
constexpr uint32_t capacity = 0x330000, chunk = 496, idleLimit = 60000;
constexpr size_t header = 21, manifest = 53, replySize = 89;
constexpr char role[] = "AHRMA-G1-U6-OTA-V1";
enum Op : uint8_t { Query, Begin, Data, Verify, Activate, Cancel, Restore };
enum Phase : uint8_t { Idle, Writing, Verified, Restarting, Trial, Locked };
enum Code : uint8_t { Ok, Format, Nonce, Busy, Signature, Layout, StartFailed,
                      Offset, Conflict, Flash, Incomplete, Hash, Image, Boot,
                      Expired, Cancelled, Journal, Health, Reverted };
inline bool valid(const uint8_t* p, size_t n) {
  if (!p || !n || n > wire::MaxPayload) return false;
  if (*p == Query) return n == 1;
  if (n < header) return false;
  const auto pos = wire::get(p+17,4);
  switch (*p) {
    case Begin: case Activate: case Restore:
      return pos >= 288 && pos <= capacity && n >= manifest+8 && n <= manifest+72;
    case Data:
      return n > header && n <= header+chunk && pos < capacity && n-header <= capacity-pos;
    case Verify: case Cancel: return n == header && pos == 0;
    default: return false;
  }
}
struct Transfer {
  Phase phase = Idle;
  uint32_t size = 0, next = 0, touched = 0;
  bool expired(uint32_t now) const {
    return (phase == Writing || phase == Verified) && uint32_t(now-touched) >= idleLimit;
  }
  Code block(uint32_t offset, size_t n) const {
    if (phase != Writing) return Busy;
    if (offset > next || offset >= size || offset % chunk || !n || n > chunk ||
        n > size-offset || (n != chunk && n != size-offset)) return Offset;
    return Ok;
  }
};
static_assert(header+chunk <= wire::MaxPayload, "UART block exceeds payload");
} // namespace update010
