"""Independent BLE reference vectors. No firmware compilation or device access."""
import struct
import unittest


def reference(values, mac="a0e6f8010203", name="AH"):
    addr = bytes.fromhex(mac)
    if len(addr) != 6 or name != "AH":
        return None
    if len(values) not in (1, 2):
        return None
    fields = sorted(map(bytes.fromhex, values), key=len)
    data = fields[-1]
    if len(fields) == 2:
        short = fields[0]
        if (len(short) == 6 and len(data) == 12 and short[:3] == data[:3] == b"\x2d\x03\x00"
                and data[3] in (short[3], (short[3] + 1) % 256)
                and data[4:6] == short[4:] and data[6:] == addr):
            data = fields[0]
        elif len(data) != 15 or fields[0] != data[:6] + data[12:]:
            return None
    if data[:2] != b'\x2d\x03':
        return None
    if len(data) == 6 and data[2] == 0:
        raw, flags = struct.unpack("bB", data[4:])
        out = dict(format="epicdrive_00", byte3=data[3], temperature_raw=data[4],
                   alert_flags=flags, shock_alert=bool(flags & 1),
                   temp_low_alert=bool(flags & 2), temp_high_alert=bool(flags & 4),
                   battery_low_alert=bool(flags & 8), battery_low_alert_confirmed=False)
        if -120 <= raw <= 120:
            out["temperature_c"] = 20 + raw / 2
        return out
    if len(data) not in (9, 15) or data[2] not in (3, 34):
        return None
    if len(data) == 15 and data[6:12] not in (addr, addr[::-1]):
        return None
    variant, seq, temp, flags = struct.unpack('<BBbB', data[2:6])
    weight, shock = struct.unpack('<HB', data[-3:])
    out = dict(format="pallet_03" if variant == 3 else "proteus_22",
               frame="both" if len(fields) == 2 else "response" if len(data) == 15 else "advertisement",
               sequence=seq, temperature_raw=data[4], alert_flags=flags,
               shock_alert=bool(flags & 1), battery_low_alert=bool(flags & 8),
               weight_raw=weight, last_shock_mg=shock * 100)
    if -120 <= temp <= 120:
        out["temperature_c"] = 20 + temp / 2
    if variant == 3:
        for i, key in enumerate(("shock", "temp_low", "temp_high", "battery_low",
                                 "weight", "temp_file", "weight_file")):
            out[key + "_alert"] = bool(flags & (1 << i))
    return out


class Vectors(unittest.TestCase):
    short = "2d0303ffed7f341205"
    long = "2d0303ffed7fa0e6f8010203341205"

    def test_prefix_independent(self):
        short = "2d0300d2f504"
        for prefix in ("247189", "98072d", "cc78ab", "021122"):
            mac = prefix + "010203"
            pair = [short, short + mac]
            expected = reference([short], mac)
            self.assertEqual(expected["temperature_c"], 14.5)
            self.assertEqual(reference(pair, mac), expected)
            self.assertEqual(reference(pair[::-1], mac), expected)
            self.assertIsNone(reference(pair, prefix + "010204"))
            self.assertIsNone(reference([short], mac, "MOKO"))
            self.assertIsNone(reference(["ff0300d2f504"], mac))
            self.assertEqual(reference([self.short], mac), reference([self.short]))

    def test_measured(self):
        for suffix, temp in (("f201", 13), ("fb01", 17.5), ("ff00", 19.5),
                             ("0001", 20), ("fe02", 19), ("fe05", 19), ("fe03", 19)):
            raw = bytes.fromhex("02010603020f180309414807ff2d030000" + suffix)
            self.assertEqual(len(raw), 19)
            d = reference([raw[13:].hex()])
            self.assertEqual((d["temperature_c"], d["temperature_raw"], d["alert_flags"]),
                             (temp, raw[17], raw[18]))

    def test_variant_00_flags(self):
        keys = ("shock_alert", "temp_low_alert", "temp_high_alert", "battery_low_alert")
        for flags in range(256):
            d = reference([f"2d0300a5fe{flags:02x}"])
            self.assertEqual(d["byte3"], 165)
            self.assertEqual(d["alert_flags"], flags)
            self.assertIs(d["battery_low_alert_confirmed"], False)
            for bit, key in enumerate(keys):
                self.assertIs(d[key], bool(flags & (1 << bit)))
            self.assertNotIn("weight_alert", d)

    def test_variant_00_bounds(self):
        for code, temp in (("88", -40), ("78", 80), ("01", 20.5), ("80", None), ("79", None)):
            d = reference(["2d030000" + code + "08"])
            self.assertEqual(d.get("temperature_c"), temp)
            self.assertTrue(d["battery_low_alert"])
        for bad in ("2d030000fe", "2d030000fe0100", "2d030100fe01", "ffff0000fe01"):
            self.assertIsNone(reference([bad]))

    def test_variant_00_pair(self):
        for short in ("2d030000fe01", "2d030000f101", "2d0300ff0000"):
            long = short + "a0e6f8010203"
            expected = reference([short])
            self.assertIsNotNone(expected)
            for pair in ([short, long], [long, short]):
                self.assertEqual(reference(pair, mac="A0E6F8010203"), expected)

    def test_00_adjacent_only(self):
        for a in range(256):
            short = f"2d0300{a:02x}f307"
            for step in (0, 1, 2, -1):
                long = f"2d0300{(a + step) % 256:02x}f307a0e6f8010203"
                expected = reference([short]) if step in (0, 1) else None
                for fields in ([short, long], [long, short]):
                    self.assertEqual(reference(fields), expected)
        for i in range(12):
            if i == 3:
                continue
            bad = bytearray.fromhex("2d030000f307a0e6f8010203")
            bad[i] ^= 1
            self.assertIsNone(reference(["2d0300fff307", bad.hex()]))

    def test_variant_00_reject_bad_pairs(self):
        short = "2d030000fe01"
        long = short + "a0e6f8010203"
        for i in range(12):
            changed = bytearray.fromhex(long)
            changed[i] ^= 2 if i == 3 else 1
            for pair in ([short, changed.hex()], [changed.hex(), short]):
                self.assertIsNone(reference(pair))
        for bad in (short, long[:-2], long + "00", short + "030201f8e6a0"):
            self.assertIsNone(reference([short, bad]))
        self.assertIsNone(reference([long]))
        self.assertIsNone(reference([short, long], name="MOKO"))
        self.assertIsNone(reference([short, long], mac="a0e6f8010204"))
        for bad in ("2d030100fe01", "ffff0000fe01"):
            self.assertIsNone(reference([bad, bad + "a0e6f8010203"]))

    def test_pallet(self):
        d = reference([self.short])
        self.assertEqual((d["temperature_c"], d["weight_raw"], d["last_shock_mg"],
                          d["sequence"]), (10.5, 4660, 500, 255))
        self.assertEqual(sum(v is True for v in d.values()), 7)
        for i, key in enumerate(("shock", "temp_low", "temp_high", "battery_low",
                                 "weight", "temp_file", "weight_file")):
            result = reference([f"2d03030100{1 << i:02x}000000"])
            self.assertTrue(result[key + "_alert"])
            self.assertEqual(sum(v is True for v in result.values()), 1)

    def test_proteus(self):
        d = reference(["2d03220178f6010203"])
        self.assertEqual(d["temperature_c"], 80)
        self.assertFalse(d["battery_low_alert"] or d["shock_alert"])
        self.assertNotIn("weight_alert", d)
        self.assertEqual(reference(["2d0322018809000000"])["temperature_c"], -40)
        self.assertNotIn("temperature_c", reference(["2d0322018009000000"]))

    def test_response(self):
        self.assertEqual(reference([self.long])["frame"], "response")
        self.assertEqual(reference([self.long, self.short])["frame"], "both")
        self.assertEqual(reference([self.short, self.long])["weight_raw"], 4660)
        self.assertEqual(reference(["2d0322010009030201f8e6a0341205"])["last_shock_mg"], 500)

    def test_reject(self):
        for values in ([], [""], ["2d03"], [self.short[:-2]], [self.short + "00"],
                       ["2d030000ed000000ed000000ed00a0e6f8010203"],
                       ["2d0304000000000000"], ["032d03000000000000"],
                       [self.long, self.short[:-2] + "06"], [self.short] * 3):
            self.assertIsNone(reference(values))
        self.assertIsNone(reference([self.long], mac="a0e6f8010204"))
        self.assertIsNone(reference([self.short], mac="1122334455"))
        self.assertIsNone(reference([self.short], name="MOKO"))


if __name__ == "__main__":
    unittest.main()
