#pragma once
#include "../../shared/ahrma/UartV1.h"

namespace ahrma {
namespace u6 {

// Single owner: scanner loop. Compare actual bytes, never a hash alone.
class DuplicateFilter {
  using Report = v1::Observation;
  static constexpr size_t capacity = 128;
  static constexpr uint32_t window = 5000, busyWindow = 10000;
  struct Entry {
    Report report;
    bool valid;
  };
  Entry entries[capacity]{};

  // Parse each legacy AD block separately. Forward uncertain frames unchanged.
  static bool exemptBlock(const uint8_t* p, size_t remaining) {
    while (remaining) {
      size_t n = *p++;
      --remaining;
      if (!n) {
        while (remaining) {
          if (*p++) return true;
          --remaining;
        }
        break;
      }
      if (n > remaining) return true;
      const uint8_t type = p[0];
      const uint8_t* value = p + 1;
      const size_t size = n - 1;
      if (type == 0xff && size >= 2 && value[0] == 0x2d && value[1] == 0x03)
        return true;
      if (type == 0x08 || type == 0x09) {
        if ((size == 2 && !memcmp(value, "AH", 2)) ||
            (size >= 4 && (!memcmp(value, "MOKO", 4) || !memcmp(value, "Moko", 4))) ||
            (size >= 7 && !memcmp(value, "BeaconX", 7)))
          return true;
      }
      if (type == 0x16 && size >= 2 && value[0] == 0xab && value[1] == 0xfe)
        return true;
      if (type == 0x02 || type == 0x03) {
        if (size % 2) return true;
        for (size_t i = 0; i < size; i += 2)
          if (value[i] == 0xab && value[i + 1] == 0xfe) return true;
      }
      p += n;
      remaining -= n;
    }
    return false;
  }

  static bool exempt(const Report& r) {
    // Known BeaconX Pro also emits frames without its name or service UUID.
    constexpr uint8_t beacon[] = {0xe6, 0x3d, 0x0b, 0x0c, 0x16, 0x91};
    return r.advLen > 31 || r.rspLen > 31 || !(r.advLen + r.rspLen) ||
           !memcmp(r.mac, beacon, sizeof(beacon)) ||
           exemptBlock(r.data, r.advLen) || exemptBlock(r.data + r.advLen, r.rspLen);
  }

  static bool sameSource(const Report& a, const Report& b) {
    return a.addressType == b.addressType && !memcmp(a.mac, b.mac, sizeof(a.mac));
  }

 public:
  uint32_t suppressed = 0;

  void reset() {
    for (auto& e : entries) e.valid = false;
  }

  // Periodic cleanup prevents an idle entry surviving a full millis() cycle.
  void expire(uint32_t now, uint32_t pendingAge) {
    for (auto& e : entries)
      if (e.valid && now - e.report.capturedMs >= busyWindow + pendingAge) e.valid = false;
  }

  bool skip(const Report& r, bool loaded = false) {
    if (exempt(r)) return false;
    for (const auto& e : entries) {
      if (!e.valid || !sameSource(r, e.report)) continue;
      const auto& prev = e.report;
      if (r.capturedMs - prev.capturedMs >= (loaded ? busyWindow : window) || r.eventType != prev.eventType ||
          r.active != prev.active || r.advLen != prev.advLen || r.rspLen != prev.rspLen ||
          memcmp(r.data, prev.data, r.advLen + r.rspLen))
        return false;
      ++suppressed;
      return true;
    }
    return false;
  }

  // Commit only after the last byte entered the UART. One entry per source
  // ensures A -> B -> A never hides a transition. Eviction only adds traffic.
  void sent(const Report& r) {
    Entry* slot = nullptr;
    uint32_t oldest = 0;
    for (auto& e : entries) {
      if (e.valid && sameSource(r, e.report)) {
        slot = &e;
        break;
      }
      const uint32_t age = e.valid ? r.capturedMs - e.report.capturedMs : UINT32_MAX;
      if (!slot || age > oldest) {
        slot = &e;
        oldest = age;
      }
    }
    if (exempt(r)) {
      if (slot->valid && sameSource(r, slot->report)) slot->valid = false;
      return;
    }
    slot->report = r;
    slot->valid = true;
  }
};
static_assert(sizeof(DuplicateFilter) <= 12 * 1024, "U6 duplicate cache budget");
} // namespace u6
} // namespace ahrma
