// Future host CI fixture. No Arduino, hardware or radio.
#include "../main/AhrmaObservation.h"
#include "../shared/ahrma/U5Link.h"
#include <cassert>
#include "../main/AhrmaQueuePolicy.h"
#include "../main/AhrmaU5Metrics.h"

static void testU5Metrics() {
  AhrmaU5::Timing timing;
  assert(timing.mean() == 0);
  timing.add(10);
  timing.add(40);
  assert(timing.mean() == 25 && timing.peak == 40);
  AhrmaU5::Maintenance schedule;
  assert(!schedule.due(249) && schedule.due(250) && !schedule.due(251));
  assert(schedule.due(UINT32_MAX - 100));
  assert(!schedule.due(148) && schedule.due(149));
  AhrmaU5::TrackerCache cache;
  int calls = 0;
  auto lookup = [&](int id) { ++calls; return id == 1; };
  assert(cache.tracker(1, lookup) && cache.tracker(1, lookup) && calls == 1);
  assert(!cache.tracker(33, lookup) && cache.tracker(1, lookup) && calls == 3);
  assert(!cache.tracker(-1, lookup));
}

static void testPublishPolicy() {
  using namespace AhrmaQueue;
  assert(classify("/BTtoMQTT/112233445566", false) == Kind::Ble);
  assert(classify("", true) == Kind::Discovery);
  assert(classify("/U5toMQTT/performance", false) == Kind::Status);
  assert(classify("/U6toMQTT/status", false) == Kind::Status);
  assert(classify("/U6toMQTT/availability", false) == Kind::Status);
  for (unsigned used = 0; used < 29; ++used)
    assert(allows(Kind::Discovery, used, 0, 18, 32));
  assert(!allows(Kind::Discovery, 29, 0, 18, 32));
  assert(!allows(Kind::Ble, 16, 16, 18, 32));
  assert(allows(Kind::Ble, 28, 15, 18, 32));
  for (unsigned used = 29; used < 32; ++used)
    assert(allows(Kind::Status, used, 0, 18, 32));
  assert(!allows(Kind::Status, 32, 0, 18, 32));
  assert(!allows(Kind::Ble, 16, 0, 18, 18));
  assert(allows(Kind::Other, 17, 0, 18, 18));
}

int main() {
  testPublishPolicy();
  testU5Metrics();
  using namespace ahrma::v1;
  U5Link link;
  Observation obs{};
  uint8_t greeting[HelloSize], build[20]{};
  hello(greeting, 1, build, 0, 0);
  Frame f{Type::Hello, 42, 0xfffffffeu, greeting, HelloSize};
  assert(link.accept(f, 0, obs) == Decision::Candidate && !link.session);
  assert(link.accept(f, 1, obs) == Decision::Ignore);
  f.sequence = 0xffffffffu;
  assert(link.accept(f, 2000, obs) == Decision::Reply);
  uint8_t status[StatusSize]{1};
  f = {Type::Status, 42, 0, status, sizeof(status)};
  assert(link.accept(f, 3000, obs) == Decision::Status && link.gaps == 0);
  assert(link.state(3000) == State::Online);
  assert(link.state(18000) == State::Degraded);
  assert(link.state(33000) == State::Offline);

  const uint8_t bytes[] = {2,1,6,3,9,'A','H',7,255,45,3,0,0,254,5,
                           13,255,45,3,0,0,254,5,160,230,248,1,2,3};
  Observation in{123,{160,230,248,1,2,3},0,0,-61,true,15,14,{}};
  memcpy(in.data, bytes, sizeof(bytes));
  uint8_t payload[78];
  f = {Type::Adv, 42, 2, payload, packAdv(in, payload)};
  assert(link.accept(f, 33001, obs) == Decision::Invalid);
  f = {Type::Status, 42, 3, status, sizeof(status)};
  assert(link.accept(f, 33002, obs) == Decision::Status);
  f = {Type::Adv, 42, 4, payload, packAdv(in, payload)};
  assert(link.accept(f, 33003, obs) == Decision::Observation && link.gaps == 1);
  assert(link.accept(f, 33004, obs) == Decision::Ignore);
  ahrma::Advertisement ad(obs);
  assert(ad.valid() && ad.getAddress().toString() == "A0:E6:F8:01:02:03");
  assert(ad.getName() == "AH" && ad.getManufacturerDataCount() == 2);
  assert(ad.getManufacturerData().size() == 6 && ad.getManufacturerData(1).size() == 12);
  assert(ad.getManufacturerData(1).substr(0,6) == ad.getManufacturerData());
  assert(ad.getPayload().size() == sizeof(bytes));
  in.advLen = 14; // A malformed AD must not borrow a byte from the response.
  in.rspLen = 15;
  assert(ad.errorReason() == nullptr);
  ahrma::Advertisement invalid(in);
  assert(!invalid.valid() && !strcmp(invalid.errorReason(), "field_overrun"));
  assert(invalid.errorOffset() == 7 && invalid.getRSSI() == -61);
  assert(invalid.getAddress().toString() == ad.getAddress().toString());
  assert(invalid.getPayload().size() == sizeof(bytes));
  assert(!memcmp(invalid.getPayload().data(), bytes, sizeof(bytes)));

  auto checkError = [](const Observation& sample, const char* reason, unsigned offset) {
    ahrma::Advertisement bad(sample);
    assert(!bad.valid() && bad.errorReason() && !strcmp(bad.errorReason(), reason));
    assert(bad.errorOffset() == offset);
  };
  Observation broken{0,{},0,0,-70,true,3,3,{2,1,6,2,255,1}};
  checkError(broken, "manufacturer_too_short", 3);
  broken.data[4] = 0x16;
  checkError(broken, "service_uuid_too_short", 3);
  broken.data[3] = 1;
  broken.data[4] = 0x0a;
  checkError(broken, "tx_power_length", 3);
  broken.data[3] = 0;
  checkError(broken, "nonzero_after_padding", 4);
  broken.advLen = 32;
  checkError(broken, "block_length", 0);
  Observation full{};
  full.advLen = full.rspLen = 31;
  full.data[61] = 1;
  checkError(full, "nonzero_after_padding", 61);
  assert(ahrma::hexBytes(full.data, sizeof(full.data)).size() == 124);
  Observation beacon{1,{},1,0,-59,true,9,7,{2,10,252,5,22,171,254,96,0,6,32,4,3,2,1,255}};
  ahrma::Advertisement moko(beacon);
  assert(moko.valid() && moko.getServiceDataCount() == 2 && moko.getTXPower() == -4);
  assert(moko.serviceUuid(0) == "0xfeab" && moko.getServiceData(0) == std::string("\x60\0",2));
  assert(moko.serviceUuid(1) == "0x01020304");
  beacon.data[3] = 2;
  assert(!ahrma::Advertisement(beacon).valid());
  f = {Type::Hello, 123, 0, greeting, HelloSize};
  assert(link.accept(f, 34000, obs) == Decision::Candidate);
  ++f.sequence;
  assert(link.accept(f, 36000, obs) == Decision::Reply && link.sessions == 2);
  assert(link.health.uptime == 0 && link.state(36000) == State::Starting);
  return 0;
}
