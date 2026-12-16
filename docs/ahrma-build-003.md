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
