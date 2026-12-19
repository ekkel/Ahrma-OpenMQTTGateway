#pragma once

#include <ArduinoJson.h>
#include <string>
#include <strings.h>

namespace EpicDrive {
// Both response layouts embed the six address bytes at offset 6.
// Variant 00 uses display order. Keep reverse-order support for 15-byte fields.
inline bool matchesAddress(const std::string& field, const std::string& mac) {
  if (mac.size() != 17 || (field.size() != 12 && field.size() != 15))
    return false;
  const char* hex = "0123456789ABCDEF";
  bool forward = true, reverse = true;
  for (size_t i = 0; i < 6; ++i) {
    const uint8_t b = field[6 + i];
    const char pair[] = {hex[b >> 4], hex[b & 15], 0};
    forward &= strncasecmp(pair, mac.c_str() + 3 * i, 2) == 0;
    reverse &= strncasecmp(pair, mac.c_str() + 3 * (5 - i), 2) == 0;
  }
  return forward || (field.size() == 15 && reverse);
}

inline bool hasCompany(const std::string& field) {
  return field.size() >= 2 && field[0] == 0x2d && field[1] == 0x03;
}

// A candidate merits raw diagnostics even if its layout is unknown.
// append() still validates lengths, variant, paired bytes and embedded address.
template <class Advertisement>
inline bool isCandidate(const Advertisement& device) {
  return device.getManufacturerDataCount() && device.getName() == "AH" &&
         hasCompany(device.getManufacturerData(0));
}

inline void appendMeasurements(JsonObject out, const uint8_t* b, bool hasTemperatureAlerts) {
  // Signed half-degree offset. Omit out-of-range values but keep the raw byte.
  const int halfDegrees = b[4] < 128 ? b[4] : int(b[4]) - 256;
  out["temperature_raw"] = b[4];
  if (halfDegrees >= -120 && halfDegrees <= 120)
    out["temperature_c"] = 20.0f + 0.5f * halfDegrees;

  const uint8_t flags = b[5];
  out["alert_flags"] = flags;
  out["shock_alert"] = bool(flags & 0x01);
  out["battery_low_alert"] = bool(flags & 0x08);
  if (hasTemperatureAlerts) {
    out["temp_low_alert"] = bool(flags & 0x02);
    out["temp_high_alert"] = bool(flags & 0x04);
  }
}

// The caller preserves the original message and both raw manufacturer fields.
// Do not merge unrelated fields or two captures with different measurements.
template <class Advertisement>
inline void append(JsonObject root, const Advertisement& device) {
  const uint8_t count = device.getManufacturerDataCount();
  if (count == 0 || count > 2 || root.containsKey("epicdrive") || device.getName() != "AH")
    return;
  std::string field = device.getManufacturerData(0);
  if (!hasCompany(field))
    return;
  if (count == 2) {
    std::string other = device.getManufacturerData(1);
    // Normalize only these local copies. MQTT retains the original AD order.
    if (field.size() > other.size())
      field.swap(other);
    if (field.size() == 6 && other.size() == 12) {
      // Only variant 00 permits an adjacent byte 3, from short to long.
      // Keep the advertised byte in JSON, including across FF -> 00.
      const uint8_t step = static_cast<uint8_t>(uint8_t(other[3]) - uint8_t(field[3]));
      if (field[2] != 0 || other.compare(0, 3, field, 0, 3) != 0 || step > 1 ||
          other.compare(4, 2, field, 4, 2) != 0 ||
          !matchesAddress(other, device.getAddress().toString()))
        return;
      // Decode the short value once, exactly as for a standalone advertisement.
    } else {
      if (field.size() != 9 || other.size() != 15 ||
          field.compare(0, 6, other, 0, 6) != 0 || field.compare(6, 3, other, 12, 3) != 0)
        return;
      field.swap(other);
    }
  }

  const auto* b = reinterpret_cast<const uint8_t*>(field.data());
  if (field.size() == 6 && b[2] == 0) {
    JsonObject out = root.createNestedObject("epicdrive");
    out["format"] = "epicdrive_00";
    out["byte3"] = b[3]; // No verified meaning for this variant.
    appendMeasurements(out, b, true);
    // Bit 3 is defined on later variants only. No low-battery control yet.
    out["battery_low_alert_confirmed"] = false;
    return;
  }

  if (field.size() != 9 && field.size() != 15)
    return;
  const bool pallet = b[2] == 0x03;
  if (!pallet && b[2] != 0x22)
    return;
  const bool response = field.size() == 15;
  if (response && !matchesAddress(field, device.getAddress().toString()))
    return;

  JsonObject out = root.createNestedObject("epicdrive");
  out["format"] = pallet ? "pallet_03" : "proteus_22";
  out["frame"] = count == 2 ? "both" : (response ? "response" : "advertisement");
  out["sequence"] = b[3];
  appendMeasurements(out, b, pallet);
  if (pallet) {
    const uint8_t flags = b[5];
    out["weight_alert"] = bool(flags & 0x10);
    out["temp_file_alert"] = bool(flags & 0x20);
    out["weight_file_alert"] = bool(flags & 0x40);
  }
  const size_t pos = response ? 12 : 6;
  out["weight_raw"] = uint16_t(b[pos]) | (uint16_t(b[pos + 1]) << 8);
  out["last_shock_mg"] = unsigned(b[pos + 2]) * 100U;
}
} // namespace EpicDrive
