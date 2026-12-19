#pragma once
#include <stdint.h>

namespace AhrmaRecovery {
// All timing is relative to millis(), including rollover. Only loop owns state.
struct Retry {
  uint32_t since = 0, interval = 0;
  bool due(uint32_t now) const { return uint32_t(now - since) >= interval; }
  void reset() { interval = 0; }
  void defer(uint32_t now, uint32_t first) {
    since = now;
    interval = !interval ? first : (interval >= 15000 ? 30000 : interval * 2);
  }
};

enum class Path : uint8_t { Down, Wifi, Ethernet };
struct State {
  Retry wifi, broker;
  Path path = Path::Down;
  uint32_t changes = 0, wifiAttempts = 0, brokerFailures = 0;
  uint32_t firstConnect = 0, connectedAt = 0, boot = 0;
  bool report = false, everConnected = false;
  bool update(bool eth, bool wlan) {
    const Path next = eth ? Path::Ethernet : wlan ? Path::Wifi : Path::Down;
    if (path == next) return false;
    const bool invalidate = path != Path::Down;
    if (invalidate) ++changes;
    path = next;
    wifi.reset();
    broker.reset();
    return invalidate;
  }
  void connected(uint32_t now) {
    if (!everConnected) firstConnect = now;
    everConnected = report = true;
    connectedAt = now;
    broker.reset();
  }
};
} // namespace AhrmaRecovery
