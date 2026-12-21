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

Info info;

Error exchange(Kind request, Kind reply, unsigned seq, uint32_t start) {
  const bool probing = request == Kind::Sample;
  const uint32_t sent = millis();
  if (expired(sent, start)) return Error::SettleTimeout;
  if (!send(bus, tx, request, session, seq, info)) return Error::Tx;
  while (!expired(millis(), start)) {
    if (probing) {
      info.local = gpio_get_level(gpio_num_t(sources[seq/span]));
      if (info.local != unsigned(level(seq))) return Error::Drift;
    }
    uint8_t byte;
    const int n = uart_read_bytes(bus, &byte, 1, 0);
    if (n < 0) return Error::Read;
    if (!n) { delay(1); continue; }
    wire::Frame frame{};
    auto event = rx.feed(byte, millis(), frame);
    if (event == wire::Event::Pending) continue;
    if (event != wire::Event::Complete) return Error::Frame;
    if (!matches(frame, reply, session, seq)) return Error::Reply;
    const uint32_t now = millis();
    if (expired(now, start)) return Error::Timeout;
    info.rtt = now - sent;
    return Error::Ok;
  }
  return Error::Timeout;
}

Error sample(unsigned step, uint32_t start) {
  const auto pin = gpio_num_t(sources[step/span]);
  const bool high = level(step);
  info.local = 2;
  info.released = false;
  if (gpio_set_pull_mode(pin, high ? GPIO_PULLUP_ONLY : GPIO_PULLDOWN_ONLY) != ESP_OK)
    return Error::Pull;
  delay(6);
  info.elapsed = millis() - start;
  if (expired(millis(), start)) return Error::SettleTimeout;
  info.local = gpio_get_level(pin);
  if (info.local != unsigned(high)) return Error::Level;
  return exchange(Kind::Sample, Kind::Ack, step, start);
}

void fault(unsigned seq, Error e) {
  info.released = releaseInputs();
  info.error = info.released ? e : Error::Release;
  send(bus, tx, Kind::Fault, session, seq, info);
}

void runOnce() {
  finished = true;
  info.released = releaseInputs();
  if (!info.released) return fault(0, Error::Release);
  info.stage = Kind::Ping;
  for (unsigned i = 0; i < pings; ++i) {
    delay(2);
    uint8_t mask = 0;
    for (unsigned j = 0; j < 2; ++j)
      if (gpio_get_level(gpio_num_t(sources[j]))) mask |= 1u << j;
    if (!i) info.idle = mask;
    info.varying |= info.idle ^ mask;
    const uint32_t start = millis();
    const auto e = exchange(Kind::Ping, Kind::Pong, i, start);
    if (e != Error::Ok) {
      info.elapsed = millis() - start;
      return fault(i, e);
    }
  }
  unsigned step = 0;
  while (step < total) {
    const uint32_t start = millis();
    info.stage = Kind::Sample;
    Error e = sample(step, start);
    info.released = releaseInputs();
    info.elapsed = millis() - start;
    if (!info.released) return fault(step, Error::Release);
    if (e == Error::Level) {
      // Only a pre-transmit mismatch is isolated. Never retry a loaded line.
      info.error = e;
      info.stage = Kind::Skip;
      const uint32_t resumeStart = millis();
      e = exchange(Kind::Skip, Kind::Resume, step, resumeStart);
      info.elapsed = millis() - resumeStart;
      if (e != Error::Ok) return fault(step, e);
      info.error = Error::Ok;
      step = (step/span+1)*span;
    } else if (e != Error::Ok) {
      return fault(step, e);
    } else {
      ++step;
    }
    delay(8);
  }
  send(bus, tx, Kind::Done, session, step, info);
}
} // namespace

void setup() {
  if (!localRole(true)) return;
  const auto* app = esp_ota_get_running_partition();
  if (!app || app->size != 0x330000 || (app->address != 0x10000 && app->address != 0x340000)) return;
  const auto* other = esp_ota_get_next_update_partition(app);
  info.slots = app->address == 0x10000 ? 1 : 2;
  if (other && other->size == 0x330000 &&
      other->address == (app->address == 0x10000 ? 0x340000u : 0x10000u))
    info.slots = 3;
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
