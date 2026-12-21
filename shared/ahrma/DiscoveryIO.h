#pragma once
#include "Discovery009.h"
#include <driver/gpio.h>
#include <driver/uart.h>
#include <esp_mac.h>

namespace discovery009 {
inline bool localRole(bool scanner) {
  uint8_t mac[6];
  return esp_efuse_mac_get_default(mac) == ESP_OK && identity(mac, scanner);
}
inline bool floatingInput(int pin) {
  gpio_config_t cfg{};
  cfg.pin_bit_mask = 1ULL << pin;
  cfg.mode = GPIO_MODE_INPUT;
  cfg.pull_up_en = GPIO_PULLUP_DISABLE;
  cfg.pull_down_en = GPIO_PULLDOWN_DISABLE;
  cfg.intr_type = GPIO_INTR_DISABLE;
  return gpio_config(&cfg) == ESP_OK;
}
inline bool send(uart_port_t uart, wire::Encoder& enc, Kind k, uint64_t session, uint32_t seq) {
  uint8_t data[9] = {'H','D','9'};
  const auto& board = pair009;
  memcpy(data + 3, k == Kind::Ack || k == Kind::Start ? board.u5 : board.u6, 6);
  const size_t n = enc.encode(static_cast<wire::Type>(k), session, seq, data, sizeof(data));
  return n && uart_tx_chars(uart, reinterpret_cast<const char*>(enc.wire), n) == int(n);
}
} // namespace discovery009
