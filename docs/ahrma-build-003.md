# Ahrma Gateway V2.1 Build 003 BLE diagnostics

The ahrma-gateway-v2 environment enables AHRMA_JUMBO_DIAGNOSTICS.
Remove that flag to disable diagnostics. Existing device filters and pubAdvData apply.
Only device messages for the A0:E6:F8 prefix receive additional fields after decoding.

- rawpayload contains NimBLE 2.5.0 AD bytes as hex, potentially including scan response data.
- rawpayload_length counts bytes.
- manufacturerdata_all lists all type 0xff values in order, including company IDs.
- manufacturerdata_count counts those values.
- manufacturerdata_length gives the first value's byte length or zero if absent.

If hex conversion would exceed 255 bytes or JSON capacity checks fail, the gateway
logs a warning and submits the original message. Monitor heap and queue pressure.
Compare active and passive scans with synchronized captures. Verify unchanged
non-target messages, existing manufacturerdata and MQTT delivery. For example,
02010603ff2d0304ff010200 represents 12 bytes with values 2d03 and 010200.
No sensor measurements are inferred from these bytes.

## EpicDrive variant 0x00

With AHRMA_EPICDRIVE_DECODER and diagnostics enabled, the existing device
topic gains one epicdrive object for AH devices with a six-byte manufacturer
value beginning 2d0300. An optional second 12-byte field must repeat all six
bytes followed by the advertiser MAC in display order. Either field can arrive
first. A mismatch or standalone 12-byte value leaves only the original data
and diagnostics. The decoder preserves rawpayload, the first manufacturerdata
and the received order of manufacturerdata_all.
The original filters, including pubAdvData, apply. If the extended JSON
does not fit, the gateway retries with Build 003 diagnostics alone.

| Field in epicdrive | Meaning |
|---|---|
| format | epicdrive_00 |
| byte3 | Uninterpreted unsigned byte |
| temperature_raw | Unsigned byte 4 |
| temperature_c | Signed byte 4 divided by two plus 20. Omitted outside the assumed -40 to 80 °C range. |
| alert_flags | Complete unsigned byte 5, including unknown bits |
| shock_alert | Bit 0 |
| temp_low_alert | Bit 1 |
| temp_high_alert | Bit 2 |
| battery_low_alert | Bit 3, provisional mapping only |
| battery_low_alert_confirmed | Always false for this variant, regardless of the bit value |

Alerts can remain set after the original condition ends. Do not count
repeated true values as distinct events. No battery percentage is inferred.
