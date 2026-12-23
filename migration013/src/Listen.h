#pragma once
#include <ahrma/Listen013.h>
#include <driver/uart.h>
#include <esp_mac.h>
#include <driver/gpio.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>
#include <atomic>
#include <esp_system.h>
#if !defined(CONFIG_IDF_TARGET_ESP32) || !defined(AHRMA_LISTEN_015)
#error "Use the dedicated Gateway 3 profile"
#endif
namespace listen013 {
constexpr uint8_t target[6] = {0x34,0x86,0x5d,0x22,0x1b,0xf0};
static bool approved() {
  uint8_t m[6];
  return esp_efuse_mac_get_default(m)==ESP_OK && memcmp(m,target,6)==0;
}
// Single writer. A published row is immutable until reboot.
static char rows[windows][640];
static std::atomic<unsigned> published{0};
static void poll() {
  constexpr auto port = UART_NUM_2;
  enum Phase { Wait, Select, Settle, Listen, Report, Stop };
  static Phase phase = Wait;
  static unsigned pos = 0;
  static uint32_t since = 0, elapsed = 0, faults = 0;
  static Counts counts;
  static Levels levels;
  static uint32_t lastRx, maxGap;
  static QueueHandle_t events = nullptr;
  static bool owned = false;
  static const char* error = nullptr;
  const uint32_t now = millis();
  auto fail = [&](const char* reason) { error = reason; phase = Report; };
  if (phase == Stop) return;
  if (phase == Wait) {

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
    levels = Levels{};
    lastRx = maxGap = 0;
    // Explicit floating inputs. Avoid automatic RX pull-ups on GPIO4/32/33.
    gpio_config_t input{};
    input.pin_bit_mask = 1ULL << pins[pos];
    input.mode = GPIO_MODE_INPUT;
    input.pull_up_en = GPIO_PULLUP_DISABLE;
    input.pull_down_en = GPIO_PULLDOWN_DISABLE;
    input.intr_type = GPIO_INTR_DISABLE;
    if (gpio_config(&input) != ESP_OK) return fail("rx_error");
    esp_rom_gpio_connect_in_signal(pins[pos], U2RXD_IN_IDX, false);
    since = now;
    if (pos) { phase = Settle; return; }
    // Never flush the first bytes from GPIO35.
    phase = Listen;
  }
  if (phase == Settle) {
    if (now-since < 250) return;
    if (uart_flush_input(port)!=ESP_OK) return fail("flush_error");
    xQueueReset(events);
    since = now;
    phase = Listen;
  }
  if (phase == Listen) {
    levels.sample(gpio_get_level(static_cast<gpio_num_t>(pins[pos])) != 0);
    elapsed = now - since;
    if (elapsed - lastRx > maxGap) maxGap = elapsed - lastRx;
    uart_event_t ev;
    for (unsigned i=0; i<32 && xQueueReceive(events,&ev,0)==pdTRUE; ++i)
      if (ev.type != UART_DATA) ++faults;
    uint8_t buf[256];
    for (unsigned i=0; i<8; ++i) {
      int n=uart_read_bytes(port,buf,sizeof(buf),0);
      if (n>0) lastRx = elapsed;
      if (n<0) return fail("read_error");
      for (int j=0; j<n; ++j) counts.feed(buf[j]);
      if (n<int(sizeof(buf))) break;
    }

    if (elapsed < 30000) return;
    phase = Report;
  }
  if (phase != Report) return;
  const bool last = error || pos+1==windows;
  if (last && owned) { uart_driver_delete(port); owned=false; }
  int n = snprintf(rows[pos],sizeof(rows[pos]),
      "{\"window\":%u,\"state\":\"%s\",\"gpio\":%d,\"ms\":%lu,\"bytes\":%lu,"
      "\"version_frames\":%lu,\"sensor_frames\":%lu,\"ah_text\":%lu,"
      "\"manufacturer_text\":%lu,\"uart_events\":%lu,\"version_14\":%lu,"
      "\"rst\":%lu,\"boot\":%lu,\"download\":%lu,\"bad_sums\":%lu,\"samples\":%lu,\"high\":%lu,\"changes\":%lu,\"max_gap_ms\":%lu,\"last\":%s}",
      pos+1, error ? error : "sample", pins[pos], (unsigned long)elapsed,
      (unsigned long)counts.bytes, (unsigned long)counts.versions,
      (unsigned long)counts.sensors, (unsigned long)counts.names,
      (unsigned long)counts.fields, (unsigned long)faults,
      (unsigned long)counts.version14, (unsigned long)counts.resets,
      (unsigned long)counts.boots, (unsigned long)counts.downloads,
      (unsigned long)counts.badSums,
      (unsigned long)levels.samples, (unsigned long)levels.high,
      (unsigned long)levels.changes, (unsigned long)maxGap, last ? "true" : "false");
  if (n<=0 || size_t(n)>=sizeof(rows[pos])) { phase=Stop; return; }
  published.store(pos+1);
  if (last) phase=Stop;
  else { ++pos; phase=Select; }
}

// Immutable after setup. One level sweep per loop, no interrupts or TX.
static char early[1024] = "null";
static void observeStart() {
  gpio_config_t input{};
  for (unsigned i=0; i<sweep; ++i) input.pin_bit_mask |= 1ULL << pins[i];
  input.mode = GPIO_MODE_INPUT;
  input.pull_up_en = GPIO_PULLUP_DISABLE;
  input.pull_down_en = GPIO_PULLDOWN_DISABLE;
  input.intr_type = GPIO_INTR_DISABLE;
  if (gpio_config(&input)!=ESP_OK) return;
  Levels levels[sweep]{};
  unsigned first[sweep]{};
  poll();
  const unsigned start = millis();
  while (millis()-start < 5000) {
    for (unsigned i=0; i<sweep; ++i) {
      auto& l = levels[i];
      l.sample(gpio_get_level(static_cast<gpio_num_t>(pins[i])) != 0);
      if (l.changes == 1 && !first[i]) first[i] = l.samples;
    }
    poll();
    delay(1);
  }
  size_t used = 0;
  auto append = [&](const char* fmt, auto... args) {
    int n = snprintf(early+used, sizeof(early)-used, fmt, args...);
    if (n<0 || size_t(n)>=sizeof(early)-used) {
      strcpy(early,"null");
      return false;
    }
    used += n;
    return true;
  };
  if (!append("{\"start_ms\":%u,\"ms\":%u,\"u5_reset\":%u,\"samples\":%u,\"pins\":[",
              start,unsigned(millis()-start),unsigned(esp_reset_reason()),unsigned(levels[0].samples))) return;
  for (unsigned i=0; i<sweep; ++i)
    if (!append("%s{\"gpio\":%d,\"high\":%u,\"changes\":%u,\"first_change_sample\":%u}",
                i?",":"",pins[i],unsigned(levels[i].high),unsigned(levels[i].changes),first[i])) return;
  append("]}");
}
}
