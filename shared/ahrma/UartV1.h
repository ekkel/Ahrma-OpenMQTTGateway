#pragma once

// Build 004. No Arduino, radio or networking dependencies. All integers LE.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace ahrma {
namespace v1 {
constexpr uint8_t Version = 1;
constexpr size_t Header = 16, Trailer = 4, MaxPayload = 532;
constexpr size_t MaxRaw = Header + MaxPayload + Trailer;
constexpr size_t MaxWire = MaxRaw + MaxRaw / 254 + 2;
constexpr uint32_t LegacyScan = 1, ActiveScan = 2;
constexpr uint8_t BoardV21 = 1;

enum class Type : uint8_t {
  Hello = 0x01, HelloAck = 0x02, Status = 0x03, ScanConfig = 0x04,
  Result = 0x05, Adv = 0x10
};

inline void put(uint8_t* dst, uint64_t value, size_t count) {
  while (count--) {
    *dst++ = static_cast<uint8_t>(value);
    value >>= 8;
  }
}
inline uint64_t get(const uint8_t* src, size_t count) {
  uint64_t value = 0;
  while (count)
    value = (value << 8) | src[--count];
  return value;
}

inline uint32_t crc32(const uint8_t* src, size_t count) {
  uint32_t crc = 0xffffffffu;
  while (count--) {
    crc ^= *src++;
    for (unsigned bitIndex = 0; bitIndex < 8; ++bitIndex)
      crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0u);
  }
  return ~crc;
}

struct Observation {
  uint32_t capturedMs;
  uint8_t mac[6]; // Display order, not ble_addr_t order.
  uint8_t addressType, eventType;
  int8_t rssi;
  bool active;
  uint8_t advLen, rspLen;
  uint8_t data[62]; // AD bytes followed immediately by response bytes.
};
static_assert(sizeof(Observation) <= 96, "Check scanner queue budget");

inline size_t packAdv(const Observation& obs, uint8_t (&p)[78]) {
  if (obs.advLen > 31 || obs.rspLen > 31)
    return 0;
  put(p, obs.capturedMs, 4);
  memcpy(p + 4, obs.mac, 6);
  p[10] = obs.addressType;
  p[11] = obs.eventType;
  p[12] = static_cast<uint8_t>(obs.rssi);
  p[13] = (obs.rspLen ? 1 : 0) | (obs.active ? 2 : 0);
  p[14] = obs.advLen;
  p[15] = obs.rspLen;
  memcpy(p + 16, obs.data, obs.advLen + obs.rspLen);
  return 16 + obs.advLen + obs.rspLen;
}

inline bool unpackAdv(const uint8_t* p, size_t n, Observation& out) {
  if (!p || n < 16 || p[14] > 31 || p[15] > 31 || n != 16u + p[14] + p[15] ||
      (p[13] & 0xfc) || bool(p[13] & 1) != bool(p[15]))
    return false;
  out.capturedMs = get(p, 4);
  memcpy(out.mac, p + 4, 6);
  out.addressType = p[10];
  out.eventType = p[11];
  out.rssi = static_cast<int8_t>(p[12]);
  out.active = (p[13] & 2) != 0;
  out.advLen = p[14];
  out.rspLen = p[15];
  memcpy(out.data, p + 16, n - 16);
  return true;
}

// Reuse one encoder per sender. The returned bytes include the trailing zero.
class Encoder {
  uint8_t raw[MaxRaw];
public:
  uint8_t wire[MaxWire];
  size_t encode(Type type, uint64_t session, uint32_t seq, const uint8_t* payload, size_t n) {
    if (!session || n > MaxPayload || (!payload && n))
      return 0;
    raw[0] = Version;
    raw[1] = static_cast<uint8_t>(type);
    put(raw + 2, session, 8);
    put(raw + 10, seq, 4);
    put(raw + 14, n, 2);
    if (n)
      memcpy(raw + Header, payload, n);
    put(raw + Header + n, crc32(raw, Header + n), Trailer);
    size_t mark = 0, pos = 1;
    for (size_t i = 0; i < Header + n + Trailer; ++i) {
      if (raw[i])
        wire[pos++] = raw[i];
      if (!raw[i] || pos - mark == 255) {
        wire[mark] = static_cast<uint8_t>(pos - mark);
        mark = pos++;
      }
    }
    wire[mark] = static_cast<uint8_t>(pos - mark);
    wire[pos++] = 0;
    return pos;
  }
};

struct Frame {
  Type type;
  uint64_t session;
  uint32_t sequence;
  const uint8_t* payload; // Valid only until the next feed().
  size_t length;
};

enum class Event { Pending, Complete, Overflow, Timeout, BadCobs, BadLength, BadCrc, BadHeader };

// Transport only. Caller checks direction, session, type and payload schema.
class Receiver {
  uint8_t buf[MaxWire - 1];
  size_t used = 0;
  bool discard = false;
  uint32_t last = 0;

  Event finish(size_t size, Frame& out) {
    size_t in = 0, n = 0;
    while (in < size) {
      const size_t count = buf[in++];
      if (!count || count - 1 > size - in)
        return Event::BadCobs;
      for (size_t j = 1; j < count; ++j)
        buf[n++] = buf[in++];
      if (count < 255 && in < size)
        buf[n++] = 0;
    }
    if (n < Header + Trailer || n > MaxRaw || get(buf + 14, 2) != n - Header - Trailer)
      return Event::BadLength;
    if (get(buf + n - Trailer, Trailer) != crc32(buf, n - Trailer))
      return Event::BadCrc;
    uint64_t session = get(buf + 2, 8);
    if (buf[0] != Version || !session)
      return Event::BadHeader;
    out = {static_cast<Type>(buf[1]), session, static_cast<uint32_t>(get(buf + 10, 4)),
           buf + Header, n - Header - Trailer};
    return Event::Complete;
  }

public:
  void loseSync() {
    discard = true;
    used = 0;
  }
  Event feed(uint8_t byteIn, uint32_t now, Frame& out) {
    if (used && now - last > 200) {
      loseSync();
      discard = byteIn != 0;
      return Event::Timeout;
    }
    last = now;
    if (!byteIn) {
      const size_t size = used;
      used = 0;
      discard = false;
      return size ? finish(size, out) : Event::Pending;
    }
    if (discard)
      return Event::Pending;
    if (used == sizeof(buf)) {
      loseSync();
      return Event::Overflow;
    }
    buf[used++] = byteIn;
    return Event::Pending;
  }
};
} // namespace v1
} // namespace ahrma
