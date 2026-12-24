#pragma once
#include <esp_mac.h>
#include "../shared/ahrma/Boards.h"

// Shared gate for the U5 UART and WiFi LED. Only verified V2.1 U5 boards.
// A missing or unreadable identity must never enable either peripheral.
namespace AhrmaU5Profile {
inline bool allowed() {
  uint8_t mac[6];
#ifdef AHRMA_HYBRID_017
  constexpr uint8_t g3[] = {0x34,0x86,0x5d,0x22,0x1b,0xf0};
  return esp_efuse_mac_get_default(mac)==ESP_OK && !memcmp(mac,g3,6);
#else
  return esp_efuse_mac_get_default(mac) == ESP_OK &&
         ahrma::approvedRole(ahrma::approvedBoards, mac, false);
#endif
}
} // namespace AhrmaU5Profile
