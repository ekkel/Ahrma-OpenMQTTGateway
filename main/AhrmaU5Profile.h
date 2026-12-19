#pragma once
#include <esp_mac.h>
#include "../shared/ahrma/Boards.h"

// Shared gate for the U5 UART and WiFi LED. Only verified V2.1 U5 boards.
// A missing or unreadable identity must never enable either peripheral.
namespace AhrmaU5Profile {
inline bool allowed() {
  uint8_t mac[6];
  return esp_efuse_mac_get_default(mac) == ESP_OK &&
         ahrma::approvedRole(ahrma::approvedBoards, mac, false);
}
} // namespace AhrmaU5Profile
