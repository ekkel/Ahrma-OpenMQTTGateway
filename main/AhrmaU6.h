#pragma once

// Temporary U5-only listener. Never attach a TX pin or acknowledge frames.
#include <driver/uart.h>

#if !defined(CONFIG_IDF_TARGET_ESP32) || defined(ZgatewaySERIAL)
#  error "Ahrma diagnostics require an ESP32 with dedicated UART2"
#endif

namespace AhrmaU6 {
constexpr uart_port_t port = UART_NUM_2;
static QueueHandle_t events = nullptr;
static bool ready = false;
static uint8_t frame[16], used = 0;
static char versionHex[17] = {};
static uint32_t bytesRead, versions, sensors, badChecksum, badHeader, rxErrors, dropped;
static uint32_t lastReport, windowStart;
static uint8_t attempts;
static bool reported, reportedVersion;

static void begin() {
  if (uart_is_driver_installed(port))
    return;
  uart_config_t cfg = {};
  cfg.baud_rate = 115200;
  cfg.data_bits = UART_DATA_8_BITS;
  cfg.parity = UART_PARITY_DISABLE;
  cfg.stop_bits = UART_STOP_BITS_1;
  cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
  cfg.source_clk = UART_SCLK_DEFAULT;
  if (uart_driver_install(port, 2048, 0, 32, &events, 0) != ESP_OK)
    return;
  if (uart_param_config(port, &cfg) != ESP_OK ||
      uart_set_pin(port, UART_PIN_NO_CHANGE, 35, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
    uart_driver_delete(port);
    return;
  }
  ready = true;
}

static void hex(char* dst, const uint8_t* src, size_t count) {
  constexpr char digits[] = "0123456789ABCDEF";
  while (count--) {
    *dst++ = digits[*src >> 4];
    *dst++ = digits[*src++ & 15];
  }
  *dst = 0;
}

static void sensor(uint32_t nowMs, bool online) {
  ++sensors;
  if (nowMs - windowStart >= 1000) {
    windowStart = nowMs;
    attempts = 0;
  }
  // queueLength is sampled by emptyQueue(). Bound bursts even within one poll.
  if (!online || attempts >= 8 || queueLength + attempts >= QueueSize - 2) {
    ++dropped;
    return;
  }
  ++attempts;
  char raw[33], mac[13];
  hex(raw, frame, 16);
  hex(mac, frame + 4, 6);
  StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc["origin"] = "/U6toMQTT/frame";
  doc["mac"] = mac;
  doc["rx_ms"] = nowMs;
  doc["seq"] = sensors;
  doc["type"] = 4;
  doc["raw"] = raw;
  doc["byte10"] = frame[10];
  doc["byte11"] = frame[11];
  doc["byte12"] = frame[12];
  doc["byte13"] = frame[13];
  doc["byte14"] = frame[14];
  if (doc.overflowed() || !enqueueJsonObject(doc))
    ++dropped;
}

static void feed(uint8_t byteIn, uint32_t nowMs, bool online) {
  frame[used++] = byteIn;
  while (used) {
    if (frame[0] == 0xff && (used == 1 || frame[1] == 0xff)) {
      if (used < 3)
        return;
      const uint8_t length = frame[2];
      if ((length == 5 || length == 13) &&
          (used < 4 || frame[3] == (length == 5 ? 0x7f : 4))) {
        if (used < length + 3)
          return;
        uint8_t sum = 0;
        for (unsigned i = 2; i < length + 2u; ++i)
          sum += frame[i];
        if (sum == frame[length + 2]) {
          if (length == 5) {
            if (!versionHex[0])
              hex(versionHex, frame, 8);
            ++versions;
          } else {
            sensor(nowMs, online);
          }
          used = 0;
          return;
        }
        ++badChecksum;
      } else {
        ++badHeader;
      }
    }
    // Slide by one to retain overlapping sync bytes after truncation or noise.
    --used;
    memmove(frame, frame + 1, used);
  }
}

static void poll(bool online) {
  const uint32_t nowMs = millis();
  if (ready) {
    uart_event_t event;
    for (int i = 0; i < 32 && xQueueReceive(events, &event, 0) == pdTRUE; ++i) {
      if (event.type == UART_FIFO_OVF || event.type == UART_BUFFER_FULL ||
          event.type == UART_FRAME_ERR || event.type == UART_PARITY_ERR) {
        ++rxErrors;
        used = 0;
      }
    }
    uint8_t chunk[256];
    for (int i = 0; i < 4; ++i) {
      int n = uart_read_bytes(port, chunk, sizeof(chunk), 0);
      if (n < 0)
        ++rxErrors;
      if (n <= 0)
        break;
      bytesRead += n;
      for (int j = 0; j < n; ++j)
        feed(chunk[j], nowMs, online);
    }
  }
  if (!online || queueLength >= QueueSize - 2 ||
      (reported && nowMs - lastReport < 60000 && (reportedVersion || !versionHex[0])))
    return;
  lastReport = nowMs;
  reported = true;
  reportedVersion = versionHex[0] != 0;
  StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc["origin"] = "/U6toMQTT/status";
  doc["ready"] = ready;
  doc["uptime_ms"] = nowMs;
  doc["rx_bytes"] = bytesRead;
  doc["version_frames"] = versions;
  if (versionHex[0])
    doc["first_version_raw"] = versionHex;
  doc["sensor_frames"] = sensors;
  doc["bad_checksum"] = badChecksum;
  doc["bad_header"] = badHeader;
  doc["uart_errors"] = rxErrors;
  doc["sensor_dropped"] = dropped;
  if (!doc.overflowed())
    enqueueJsonObject(doc);
}
} // namespace AhrmaU6
