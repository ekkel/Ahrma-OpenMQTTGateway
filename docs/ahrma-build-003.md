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

## Optional U5 UART diagnostics

Manual GitHub Actions workflow only. Leave input `u6_rx` false for the regular
Ahrma build. True selects environment and artifact `ahrma-gateway-v2-u6-rx`.
This retains the normal BLE scanner, decoder, network and 16 MB partitions.
UART2 on U5 listens at 115200 8N1 on GPIO35 after setup. No TX mapping, ACK,
boot control, U6 reconfiguration or serial bridge. An occupied driver or setup
failure leaves diagnostics inactive. No command topic is added.

Relative to the normal MQTT gateway prefix:

- `U6toMQTT/frame` carries a checksum-valid 16-byte type 4 frame. `raw` is
  uppercase hex including sync and checksum. `mac` is uppercase with no
  separators. `byte10` through `byte14` are decimal at zero-based wire offsets.
  `seq` counts valid sensor frames since boot, including locally dropped ones.
  `rx_ms` is U5 processing time in milliseconds since boot, not radio time.
- `U6toMQTT/status` reports at first online poll, on first version if later
  and approximately every minute. `ready` means driver setup succeeded.
  Check `rx_bytes`, `version_frames`, `first_version_raw`, `sensor_frames`,
  `bad_header`, `bad_checksum`, `uart_errors` and `sensor_dropped`.
  Counters are cumulative uint32 values and wrap. Header counts include
  unsupported length/type pairs and overlapping sync. UART error events can
  be lost during stalls. Sensor drops cover offline/locked periods, rate and
  queue limits, and failed enqueue, not later broker delivery failures.
  The listener drains up to 1024 bytes per loop from a 2048-byte RX buffer.
  At most eight sensor submissions per one-second window. Network stalls can
  lose data. Monitor heap and blocked messages alongside these counters.

Only FF FF 05 7F and FF FF 0D 04 are recognized. Sum the length byte through
the final data byte modulo 256 and compare with the last byte. Continuous
version traffic alone does not demonstrate sensor delivery.

For comparison subscribe to both U6 topics and `BTtoMQTT/#` on the same U5.
Exclude retained messages. Timestamp locally, normalize the BLE id to the same
MAC and compare only unambiguous nearby variant 00 records. Compare byte14
with epicdrive.temperature_raw and inspect the entire frame alongside
epicdrive.alert_flags and manufacturerdata_all. Repeated values or a missing
match are inconclusive. Use a same-device flag change with stable temperature
to test flag preservation. Do not infer a zero alarm or battery percentage
from constant fields. Check ordinary BLE/MOKO, MQTT, heap, networking and OTA.
Rollback with an approved U5 app-only OTA of the verified regular Build 003.

### Optional Gateway 1 one-shot ACK experiment

Manual workflow input `u6_ack=true` selects `ahrma-gateway-v2-u6-ack` including RX diagnostics. It takes precedence over u6_rx. Both inputs default off. Normal and RX-only targets exclude the trial. No automatic ACK on boot or receipt of a frame.

For a separately authorized test only, Gateway 1 checks its station MAC, gateway name and base topic. The existing U6toMQTT/status publishes ack_state and a random 24-character ack_challenge valid for at most 60 seconds. Only the exact challenge as plain text on EpicDrive/AHRMA_08048/commands/U6ack is accepted. Require non-retained publication and broker ACLs. The challenge protects against stale replay, not an authorized subscriber with publish access. MQTT reconnect invalidates the previous challenge. The callback does not expose a retain flag.

The listener drains buffered data and waits up to two seconds from the request for a checksum-valid 1.4 frame. Timeout or disconnect cancels pending work. An NVS marker (ahrma_ack/trial1) must commit before TX routing. One attempt per intact NVS, including failures after commit. No automatic retry or MQTT unlock. Erasing NVS removes the marker. Only five bytes FF FF 02 01 03 are requested, omitting the original firmware's trailing bytes. Wait for TX completion then reset GPIO16 and disable pulls. No type 07. Physical routing and U6 acceptance remain unknown.

Observe idle, expired, locked, failed or tx_done on status. tx_done means local transmission and pin cleanup only. Compare ack_versions and ack_sensors to subsequent counters, UART errors and simultaneous BLE flags. U5 uptime cannot prove U6 uptime. Stop on abnormal behavior. Rollback with separately approved U5 app-only b8cca6f to restore passive RX, preserving NVS.
