#pragma once
#include <ahrma/Listen013.h>
#include <driver/uart.h>
#include <esp_mac.h>
#include <atomic>
#if !defined(CONFIG_IDF_TARGET_ESP32) || !defined(AHRMA_LISTEN_013)
#error "Use the dedicated Gateway 3 profile"
#endif
namespace listen013 {
constexpr uint8_t target[6] = {0x34,0x86,0x5d,0x22,0x1b,0xf0};
static bool approved() {
  uint8_t m[6];
  return esp_efuse_mac_get_default(m)==ESP_OK && memcmp(m,target,6)==0;
}
// Single writer. A published row is immutable until reboot.
static char rows[windows][320];
static std::atomic<unsigned> published{0};
static void poll() {
  constexpr auto port = UART_NUM_2;
  enum Phase { Wait, Select, Settle, Listen, Report, Stop };
  static Phase phase = Wait;
  static unsigned pos = 0;
  static uint32_t since = 0, elapsed = 0, faults = 0;
  static Counts counts;
  static QueueHandle_t events = nullptr;
  static bool owned = false;
  static const char* error = nullptr;
  const uint32_t now = millis();
  auto fail = [&](const char* reason) { error = reason; phase = Report; };
  if (phase == Stop) return;
  if (phase == Wait) {
    if (now < 15000) return;
    if (!approved()) return fail("identity_locked");
    uart_config_t cfg{};
    cfg.baud_rate = 115200;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_is_driver_installed(port) ||
        uart_driver_install(port,4096,0,32,&events,0)!=ESP_OK) return fail("uart_unavailable");
    owned = true;
    if (uart_param_config(port,&cfg)!=ESP_OK) return fail("config_error");
    phase = Select;
  }
  if (phase == Select) {
    counts = Counts{};
    elapsed = faults = 0;
    if (uart_set_pin(port,UART_PIN_NO_CHANGE,pins[pos],UART_PIN_NO_CHANGE,UART_PIN_NO_CHANGE)!=ESP_OK)
      return fail("rx_error");
    since = now;
    phase = Settle;
    return;
  }
  if (phase == Settle) {
    if (now-since < 250) return;
    if (uart_flush_input(port)!=ESP_OK) return fail("flush_error");
    xQueueReset(events);
    since = now;
    phase = Listen;
  }
  if (phase == Listen) {
    uart_event_t ev;
    for (unsigned i=0; i<32 && xQueueReceive(events,&ev,0)==pdTRUE; ++i)
      if (ev.type != UART_DATA) ++faults;
    uint8_t buf[256];
    for (unsigned i=0; i<8; ++i) {
      int n=uart_read_bytes(port,buf,sizeof(buf),0);
      if (n<0) return fail("read_error");
      for (int j=0; j<n; ++j) counts.feed(buf[j]);
      if (n<int(sizeof(buf))) break;
    }
    elapsed=now-since;
    if (elapsed < 30000) return;
    phase = Report;
  }
  if (phase != Report) return;
  const bool last = error || pos+1==windows;
  if (last && owned) { uart_driver_delete(port); owned=false; }
  int n = snprintf(rows[pos],sizeof(rows[pos]),
      "{\"window\":%u,\"state\":\"%s\",\"gpio\":%d,\"ms\":%lu,\"bytes\":%lu,"
      "\"version_frames\":%lu,\"sensor_frames\":%lu,\"ah_text\":%lu,"
      "\"manufacturer_text\":%lu,\"uart_events\":%lu,\"last\":%s}",
      pos+1, error ? error : "sample", pins[pos], (unsigned long)elapsed,
      (unsigned long)counts.bytes, (unsigned long)counts.versions,
      (unsigned long)counts.sensors, (unsigned long)counts.names,
      (unsigned long)counts.fields, (unsigned long)faults, last ? "true" : "false");
  if (n<=0 || size_t(n)>=sizeof(rows[pos])) { phase=Stop; return; }
  published.store(pos+1);
  if (last) phase=Stop;
  else { ++pos; phase=Select; }
}
}
