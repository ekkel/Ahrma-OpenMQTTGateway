// CI builds this fixture twice from the same pinned upstream archive.
// Compare model index and the entire JSON result, including unrecognized input.
#include <cassert>
#include <iostream>
#include <decoder.h>
#include "vectors.h"
#include "../main/AhrmaObservation.h"
#include "../main/EpicDriveDecoder.h"

static TheengsDecoder decoder;
static unsigned tested;

static void compare(const char* name, const char* mac, const char* uuid,
                    const char* mfg, const char* svc) {
  StaticJsonDocument<4096> doc;
  if (name) doc["name"] = name;
  if (mac) doc["id"] = mac;
  if (uuid) doc["servicedatauuid"] = uuid;
  if (mfg) doc["manufacturerdata"] = mfg;
  if (svc) doc["servicedata"] = svc;
  JsonObject data = doc.as<JsonObject>();
#ifdef AHRMA_U5_INDEX
  TheengsDecoder::Profile profile{};
  const int result = decoder.decodeIndexed(data, &profile);
  assert(!profile.failures && profile.parsed <= profile.examined && profile.examined <= 151);
  if (result >= 0) assert(profile.hits == 1);
#else
  const int result = decoder.decodeBLEJson(data);
#endif
  assert(!doc.overflowed());
  const char* model = data["model_id"] | "";
  std::cout << result << ' ' << decoder.getTheengAttribute(model, "tag") << ' ';
  serializeJson(doc, std::cout);
  std::cout << '\n';
  ++tested;
}

static void epicPair(bool inconsistent) {
  ahrma::v1::Observation r{0, {0xa0,0xe6,0xf8,1,2,3}, 0,0,-60,true,12,14,
    {3,9,'A','H',7,255,0x2d,3,0,1,0xfe,5,
     13,255,0x2d,3,0,1,0xfe,5,0xa0,0xe6,0xf8,1,2,3}};
  if (inconsistent) r.data[25] ^= 1;
  ahrma::Advertisement ad(r);
  assert(ad.valid());
  StaticJsonDocument<1024> doc;
  JsonObject obj = doc.to<JsonObject>();
  obj["id"] = ad.getAddress().toString();
  obj["name"] = ad.getName();
  obj["manufacturerdata"] = "2d030001fe05";
#ifdef AHRMA_U5_INDEX
  assert(!decoder.hasCandidate(obj));
#endif
  EpicDrive::append(obj, ad);
  assert(obj.containsKey("epicdrive") == !inconsistent);
  if (!inconsistent) {
    assert(obj["epicdrive"]["temperature_c"].as<float>() == 19);
    assert(obj["epicdrive"]["alert_flags"].as<int>() == 5);
  }
  assert(ad.getPayload().size() == 26 && ad.getManufacturerDataCount() == 2);
}

static void prefixCases() {
  const uint8_t prefixes[][3] = {{0xa0,0xe6,0xf8}, {0x24,0x71,0x89}, {0x98,7,0x2d},
                                 {0xcc,0x78,0xab}, {0x02,0x11,0x22}};
  for (const auto& prefix : prefixes) {
    for (int test = 0; test < 13; ++test) {
      ahrma::v1::Observation r{0, {0,0,0,1,2,3}, 0,0,-60,true,12,14,
        {3,9,'A','H',7,255,0x2d,3,0,0xd2,0xf5,4,
         13,255,0x2d,3,0,0xd2,0xf5,4,0,0,0,1,2,3}};
      memcpy(r.mac, prefix, 3);
      memcpy(r.data + 20, prefix, 3);
      if (test == 1) r.rspLen = 0;
      if (test == 2) r.data[25] ^= 1; // embedded address
      if (test == 3) r.data[18] ^= 1; // different temperature
      if (test == 4) r.data[3] = 'X';
      if (test == 5) r.data[6] = 0;
      if (test == 6) r.data[8] = r.data[16] = 0x7f;
      if (test >= 7) r.data[17] = 0xd3;
      if (test == 8) { r.data[9] = 0xff; r.data[17] = 0; }
      if (test == 9) r.data[17] = 0xd4;
      if (test == 10) r.data[17] = 0xd1;
      if (test == 11) r.data[19] ^= 1;
      if (test == 12) r.data[20] ^= 1;
      const bool validPair = test < 2 || test == 7 || test == 8;
      const auto original = r;
      ahrma::Advertisement ad(r);
      assert(ad.valid());
      assert(EpicDrive::isCandidate(ad) == (test != 4 && test != 5));
      StaticJsonDocument<1024> doc;
      JsonObject obj = doc.to<JsonObject>();
      EpicDrive::append(obj, ad);
      assert(obj.containsKey("epicdrive") == validPair);
      if (validPair) {
        assert(obj["epicdrive"]["byte3"].as<int>() == original.data[9]);
        assert(obj["epicdrive"]["temperature_c"].as<float>() == 14.5f);
        assert(obj["epicdrive"]["alert_flags"].as<int>() == 4);
      }
      assert(!memcmp(ad.getPayload().data(), original.data, original.advLen + original.rspLen));
    }
  }
}

int main() {
  for (auto& r : test_servicedata) compare(nullptr,nullptr,nullptr,nullptr,r[1]);
  for (auto& r : test_mfgdata) compare(r[1],nullptr,nullptr,r[2],nullptr);
  for (auto& r : test_name_uuid_mfgsvcdata) compare(r[1],nullptr,r[2],r[3],r[4]);
  for (auto& r : test_name_mac_uuid_mfgsvcdata) compare(r[1],r[2],r[3],r[4],r[5]);
  for (auto& r : test_uuid_name_svcdata) compare(r[2],nullptr,r[1],nullptr,r[3]);
  for (auto& r : test_uuid) {
    const bool service = !strcmp(r[2], "servicedata");
    compare(nullptr,nullptr,r[1],service ? nullptr : r[3],service ? r[3] : nullptr);
  }
  for (auto& r : test_mac_mfgdata) compare(nullptr,r[1],nullptr,r[2],nullptr);
  for (auto& r : test_mac_mfgsvcdata) compare(nullptr,r[1],nullptr,r[2],r[3]);
  assert(tested == 567);
  compare(nullptr,nullptr,nullptr,nullptr,nullptr);
  compare("AH","A0:E6:F8:01:02:03",nullptr,"2d030001fe05",nullptr);
  compare("AH","A0:E6:F8:01:02:03",nullptr,"2d030001fe18",nullptr);
  compare("AH","A0:E6:F8:01:02:03","0xfeab","2d030001fe05","4001000a2a");
  compare(nullptr,nullptr,"feab",nullptr,"60000a010001018000800080");
  compare("Unknown",nullptr,"0xffff","ffff0000","000000");
  prefixCases();
  epicPair(false);
  epicPair(true);
  std::cerr << tested << " parity inputs\n";
}
