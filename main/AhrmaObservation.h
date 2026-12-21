#pragma once

// Radio-independent, non-owning view. The source record lives through publication.
#include "../shared/ahrma/UartV1.h"
#include <initializer_list>
#include <string>

namespace ahrma {
inline std::string hexBytes(const uint8_t* src, size_t n) {
  constexpr char digits[] = "0123456789abcdef";
  std::string result(n * 2, '0');
  for (size_t i = 0; i < n; ++i) {
    result[2 * i] = digits[src[i] >> 4];
    result[2 * i + 1] = digits[src[i] & 15];
  }
  return result;
}

class Advertisement {
  struct Field {
    uint8_t offset, size, uuidBytes;
  };
  const v1::Observation& obs;
  // A nonempty AD structure needs at least a length and a type.
  Field manufacturer[31]{}, service[16]{}, name{}, power{};
  uint8_t manufacturers = 0, services = 0;
  bool completeName = false, good = false;

  const char* reason = nullptr;
  uint8_t errorAt = 0;

  bool reject(const char* why, size_t offset) {
    reason = why;
    errorAt = static_cast<uint8_t>(offset);
    return false;
  }

  bool block(size_t pos, size_t end) {
    while (pos < end) {
      const size_t start = pos;
      const uint8_t size = obs.data[pos++];
      if (!size) {
        while (pos < end)
          if (obs.data[pos++] != 0)
            return reject("nonzero_after_padding", pos - 1);
        break;
      }
      if (size > end - pos)
        return reject("field_overrun", start);
      const uint8_t type = obs.data[pos++];
      Field f{static_cast<uint8_t>(pos), static_cast<uint8_t>(size - 1), 0};
      if (type == 0xff) {
        if (manufacturers >= 31) return reject("manufacturer_limit", start);
        if (f.size < 2)
          return reject("manufacturer_too_short", start);
        manufacturer[manufacturers++] = f;
      } else if (type == 0x16 || type == 0x20 || type == 0x21) {
        f.uuidBytes = type == 0x16 ? 2 : (type == 0x20 ? 4 : 16);
        if (services >= 16) return reject("service_limit", start);
        if (f.size < f.uuidBytes)
          return reject("service_uuid_too_short", start);
        service[services++] = f;
      } else if ((type == 8 || type == 9) && !completeName) {
        name = f;
        completeName = type == 9;
      } else if (type == 0x0a) {
        if (f.size != 1)
          return reject("tx_power_length", start);
        power = f;
      }
      pos += f.size;
    }
    return true;
  }

  std::string value(const Field& f) const {
    return std::string(reinterpret_cast<const char*>(obs.data + f.offset + f.uuidBytes),
                       f.size - f.uuidBytes);
  }

public:
  explicit Advertisement(const v1::Observation& source) : obs(source) {
    if (obs.advLen > 31 || obs.rspLen > 31) {
      reject("block_length", obs.advLen > 31 ? 0 : obs.advLen);
      return;
    }
    good = block(0, obs.advLen) && block(obs.advLen, obs.advLen + obs.rspLen);
  }
  const char* errorReason() const { return reason; }
  uint8_t errorOffset() const { return errorAt; }
  bool valid() const { return good; }
  struct Bytes {
    const uint8_t* ptr;
    size_t count;
    const uint8_t* data() const { return ptr; }
    size_t size() const { return count; }
  };
  Bytes getPayload() const { return {obs.data, size_t(obs.advLen) + obs.rspLen}; }
  struct Address {
    const v1::Observation& record;
    uint8_t getType() const { return record.addressType; }
    std::string toString() const {
      constexpr char digits[] = "0123456789ABCDEF";
      std::string mac(17, ':');
      for (size_t i = 0; i < 6; ++i) {
        mac[3*i] = digits[record.mac[i] >> 4];
        mac[3*i+1] = digits[record.mac[i] & 15];
      }
      return mac;
    }
  };
  Address getAddress() const { return {obs}; }
  uint8_t getAdvType() const { return obs.eventType; }
  int8_t getRSSI() const { return obs.rssi; }
  bool haveName() const { return name.size != 0; }
  std::string getName() const { return value(name); }
  bool haveTXPower() const { return power.size != 0; }
  int8_t getTXPower() const { return static_cast<int8_t>(obs.data[power.offset]); }
  bool haveManufacturerData() const { return manufacturers != 0; }
  uint8_t getManufacturerDataCount() const { return manufacturers; }
  std::string getManufacturerData(uint8_t i = 0) const {
    return i < manufacturers ? value(manufacturer[i]) : std::string();
  }
  bool haveServiceData() const { return services != 0; }
  uint8_t getServiceDataCount() const { return services; }
  std::string getServiceData(uint8_t i) const {
    return i < services ? value(service[i]) : std::string();
  }
  std::string serviceUuid(uint8_t i) const {
    if (i >= services)
      return {};
    const Field& f = service[i];
    uint8_t uuid[16];
    for (size_t j = 0; j < f.uuidBytes; ++j)
      uuid[j] = obs.data[f.offset + f.uuidBytes - 1 - j];
    std::string result = hexBytes(uuid, f.uuidBytes);
    if (f.uuidBytes < 16)
      return "0x" + result;
    for (size_t pos : {20, 16, 12, 8})
      result.insert(pos, "-");
    return result;
  }
};
} // namespace ahrma
