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

// Preserve the BLE backlog limit. Keep the three linked U5/U6 reports together
// even when a connect/reconnect generates a burst of discovery messages.
inline bool allows(Kind kind, unsigned used, unsigned ble, unsigned base, unsigned capacity) {
  if (used >= capacity || base < 3) return false;
  if (kind == Kind::Status) return true;
  if (capacity == base) return kind != Kind::Ble || used < base - 2;
  return used < capacity - 3 && (kind != Kind::Ble || ble < base - 2);
}
} // namespace AhrmaQueue
