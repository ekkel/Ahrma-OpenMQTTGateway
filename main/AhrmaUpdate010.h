#pragma once
#include "../shared/ahrma/Update010.h"
#include <esp_mac.h>

// Only the existing UART reader touches the encoder, driver and link state.
namespace AhrmaU5 {
namespace bridge010 {
namespace ota = update010;
struct Request {
  uint32_t id, queued;
  size_t size;
  uint8_t data[wire::MaxPayload];
};
struct Response {
  uint32_t id;
  uint8_t data[ota::replySize];
};
static QueueHandle_t requests, replies, reports;
struct Progress {
  uint32_t offset;
  uint8_t phase, slot, code, last;
};
static void publish() {
  Progress r;
  if (!reports || !xQueueReceive(reports, &r, 0)) return;
  static const char* phases[] = {"idle","writing","verified","restarting","trial","locked"};
  static StaticJsonDocument<JSON_MSG_BUFFER> doc;
  doc.clear();
  doc["origin"] = "/U6toMQTT/update";
  doc["state"] = phases[r.phase];
  doc["running_slot"] = r.slot;
  doc["offset"] = r.offset;
  doc["code"] = r.code;
  doc["last"] = r.last;
  enqueueJsonObject(doc, 0);
}
static uint32_t pending;
static uint64_t target;
static bool init() {
  uint8_t mac[6];
  if (esp_efuse_mac_get_default(mac) != ESP_OK || memcmp(mac, ota::u5, 6)) return false;
  reports = xQueueCreate(1, sizeof(Progress));
  requests = xQueueCreate(1, sizeof(Request));
  replies = xQueueCreate(1, sizeof(Response));
  return requests && replies;
}
static void pump() {
  static Request req;
  if (!requests || !replies || !xQueueReceive(requests, &req, 0)) return;
  if (!routed || !link.session || link.age(millis()) >= 15000 ||
      millis()-req.queued > 1000) return;
  target = link.session;
  pending = req.id;
  const size_t n = encoder.encode(ota::request, target, pending, req.data, req.size);
  if (!n || uart_write_bytes(port, encoder.wire, n) != int(n)) ++counts.uart;
}
static bool received(const wire::Frame& f) {
  if (f.type != ota::response) return false;
  if (!replies || !pending || f.sequence != pending || f.session != target ||
      target != link.session || f.length != ota::replySize) return true;
  Response r{};
  r.id = pending;
  pending = 0;
  memcpy(r.data, f.payload, sizeof(r.data));
  if (r.data[88] != 10 || r.data[1] > ota::Locked || r.data[2] > 1) return true;
  xQueueOverwrite(replies, &r);
  static uint32_t last;
  static uint8_t phase = 255;
  if (reports && (phase != r.data[1] || r.data[0] || millis()-last >= 5000)) {
    last = millis();
    phase = r.data[1];
    Progress report{uint32_t(wire::get(r.data+4,4)), phase, r.data[2], r.data[0], r.data[3]};
    xQueueOverwrite(reports, &report);
  }
  return true;
}
static int digit(char c) {
  if (c >= '0' && c <= '9') return c-'0';
  if (c >= 'a' && c <= 'f') return c-'a'+10;
  return -1;
}
} // namespace bridge010
} // namespace AhrmaU5

// Synchronous WebServer has a single caller. No HTTP task accesses UART.
int relayU6Block010(const String& body, String& result) {
  using namespace AhrmaU5::bridge010;
  static Request req;
  if (!requests || !replies) return 503;
  if (!body.length() || body.length() > sizeof(req.data)*2 || body.length()%2) return 400;
  req.size = body.length()/2;
  for (size_t i = 0; i < req.size; ++i) {
    const int hi = digit(body[2*i]), lo = digit(body[2*i+1]);
    if (hi < 0 || lo < 0) return 400;
    req.data[i] = uint8_t(hi*16+lo);
  }
  if (!update010::valid(req.data, req.size)) return 400;
  if (!++req.id) ++req.id;
  req.queued = millis();
  if (!xQueueSend(requests, &req, 0)) return 503;
  Response reply{};
  while (millis()-req.queued < 3500) {
    if (!xQueueReceive(replies, &reply, pdMS_TO_TICKS(50)) || reply.id != req.id) continue;
    const char* hex = "0123456789abcdef";
    if (!result.reserve(sizeof(reply.data)*2)) return 503;
    for (uint8_t b : reply.data) {
      result += hex[b>>4];
      result += hex[b&15];
    }
    return 200;
  }
  return 504;
}
