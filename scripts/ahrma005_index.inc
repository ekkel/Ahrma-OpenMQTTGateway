// Build 005: generated in the CI workspace only. Keep upstream match and extraction.
#ifdef NO_MAC_ADDR
#error "The index requires the default MAC-aware Theengs rules"
#endif
#ifdef ARDUINO
#include <esp_timer.h>
static unsigned ahrmaClock() { return static_cast<unsigned>(esp_timer_get_time()); }
#else
static unsigned ahrmaClock() { return 0; }
#endif

static_assert(sizeof(_devices) / sizeof(_devices[0]) == 151, "Theengs table changed");
static bool ahrmaCandidate(unsigned model, const char* svc, const char* mfg,
                           const char* name, const char* uuid) {
  if (uuid && !strncmp(uuid, "0x", 2)) uuid += 2;
  const auto at = [](const char* data, size_t offset, const char* text) {
    return offset <= strlen(data) && !strncmp(data + offset, text, strlen(text));
  };
  switch (model) {
// GENERATED_CASES
    default: return true;
  }
}

bool TheengsDecoder::hasCandidate(JsonObject& data) {
  const char* svc = data[SVC_DATA];
  const char* mfg = data[MFG_DATA];
  const char* name = data["name"];
  const char* uuid = data["servicedatauuid"];
  for (unsigned i = 0; i < sizeof(_devices) / sizeof(_devices[0]); ++i)
    if (ahrmaCandidate(i, svc, mfg, name, uuid)) return true;
  return false;
}

int TheengsDecoder::decodeBLEJson(JsonObject& jsondata) {
  return decodeIndexed(jsondata, nullptr);
}

int TheengsDecoder::decodeIndexed(JsonObject& jsondata, Profile* profile) {
  unsigned stageStart = profile ? ahrmaClock() : 0;
