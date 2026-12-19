#pragma once
#include <esp_mac.h>
#include <string.h>

// Shared gate for the U5 UART and WiFi LED. Only verified V2.1 U5 boards.
// A missing or unreadable identity must never enable either peripheral.
namespace AhrmaU5Profile {
inline bool allowed() {
  static const uint8_t approved[][6] = {
      {0x34, 0x86, 0x5d, 0x22, 0x08, 0x48}, // Gateway 1
  };
  uint8_t mac[6];
  if (esp_efuse_mac_get_default(mac) != ESP_OK) return false;
  for (const auto& address : approved)
    if (!memcmp(mac, address, sizeof(mac))) return true;
  return false;
}
} // namespace AhrmaU5Profile
