#ifdef AHRMA_DISCOVERY_U6
#include <Arduino.h>
#include <esp_ota_ops.h>
#include <esp_random.h>
#include <ahrma/DiscoveryIO.h>
#if !defined(CONFIG_IDF_TARGET_ESP32) || defined(AHRMA_U6_SCANNER)
#error "Use the dedicated ESP32 discovery profile"
#endif

namespace {
using namespace discovery009;
constexpr uart_port_t bus = UART_NUM_1;
wire::Receiver rx;
wire::Encoder tx;
uint64_t session;
uint32_t beacon, previous;
bool ready, finished;

bool releaseInputs() {
  bool ok = true;
  for (int pin : sources)
    if (!floatingInput(pin)) ok = false;
  return ok;
}

// Poll a short FIFO only. No MQTT, logging, flash operations or blocking TX
// while bias is applied. Missing ACK or uncertain local level ends the run.
bool sample(unsigned step) {
  const auto pin = gpio_num_t(sources[step / width]);
  const bool high = level(step);
  const uint32_t start = millis();
  if (gpio_set_pull_mode(pin, high ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY) != ESP_OK)
    return false;
  delay(6);
  if (expired(millis(), start) || gpio_get_level(pin) != int(high) ||
      !send(bus, tx, Kind::Sample, session, step)) return false;
  while (!expired(millis(), start)) {
    uint8_t byte;
    const int n = uart_read_bytes(bus, &byte, 1, 0);
    if (n < 0 || gpio_get_level(pin) != int(high)) return false;
    if (!n) { delay(1); continue; }
    wire::Frame frame{};
    auto event = rx.feed(byte, millis(), frame);
    if (event != wire::Event::Pending)
      return event == wire::Event::Complete && matches(frame, Kind::Ack, session, step) &&
             !expired(millis(), start);
  }
  return false;
}

void runOnce() {
  finished = true;
  bool ok = releaseInputs();
  unsigned step = 0;
  while (ok && step < steps) {
    ok = sample(step);
    if (!releaseInputs()) ok = false;
    if (ok) ++step;
    delay(8);
  }
  if (!releaseInputs()) ok = false;
  send(bus, tx, ok ? Kind::Done : Kind::Fault, session, step);
}
} // namespace

void setup() {
  if (!localRole(true)) return;
  const auto* app = esp_ota_get_running_partition();
  if (!app || app->size != 0x330000 || (app->address != 0x10000 && app->address != 0x340000)) return;
  esp_fill_random(&session, sizeof(session));
  if (!session || uart_is_driver_installed(bus)) return;
  uart_config_t cfg{};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_driver_install(bus, 1024, 0, 0, nullptr, 0) != ESP_OK ||
      uart_param_config(bus, &cfg) != ESP_OK ||
      uart_set_pin(bus, 19, 18, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) return;
  ready = true;
}
void loop() {
  delay(2);
  if (!ready || finished) return;
  const uint32_t now = millis();
  if (now - previous >= 1000) {
    previous = now;
    send(bus, tx, Kind::Ready, session, ++beacon);
  }
  uint8_t bytes[64];
  const int n = uart_read_bytes(bus, bytes, sizeof(bytes), 0);
  for (int i = 0; i < n; ++i) {
    wire::Frame frame{};
    if (rx.feed(bytes[i], now, frame) == wire::Event::Complete && beacon >= 2 &&
        matches(frame, Kind::Start, session, beacon)) {
      runOnce();
      return;
    }
  }
}
#endif
