#pragma once
#include <string.h>

namespace AhrmaQueue {
enum class Kind { Ble, Discovery, Status, Other };

inline Kind classify(const char* origin, bool retainedTopic) {
  if (!strncmp(origin, "/BTtoMQTT/", 10)) return Kind::Ble;
  if (!strcmp(origin, "/U6toMQTT/status") || !strcmp(origin, "/U6toMQTT/availability") ||
      !strcmp(origin, "/U5toMQTT/performance") || !strcmp(origin, "/SYStoMQTT"))
    return Kind::Status;
  return retainedTopic ? Kind::Discovery : Kind::Other;
}

// Keep the legacy limit on smaller allocations. Reserve three status slots
// on the expanded allocation, shared by all non-status producers.
inline unsigned bleLimit(unsigned base, unsigned capacity, bool expanded) {
  if (base < 3 || capacity < base) return 0;
  return expanded && capacity > base ? capacity - 3 : base - 2;
}

// Keep the three linked U5/U6 reports together
// even when a connect/reconnect generates a burst of discovery messages.
inline bool allows(Kind kind, unsigned used, unsigned ble, unsigned base, unsigned capacity, bool expanded = false) {
  if (used >= capacity || base < 3) return false;
  if (kind == Kind::Status) return true;
  if (capacity == base) return kind != Kind::Ble || used < base - 2;
  return used < capacity - 3 && (kind != Kind::Ble || ble < bleLimit(base, capacity, expanded));
}
} // namespace AhrmaQueue
