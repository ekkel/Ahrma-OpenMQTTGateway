# Ahrma V2.1 Build 004 — scanner prototype

Local source only. Initial milestone before U5 integration. No deployment, OTA, remote configuration or CI job in this step.
The existing Build 003 firmware cannot consume these frames. Never use its U6ack command with this protocol.

## Boundaries

- The independent PlatformIO project directory is u6. Target ahrma-v21-u6-scan uses the same platform release and NimBLE-Arduino 2.5.0 as the U5 baseline but inherits no U5 network modules. The root project still builds U5. Any future compilation must use approved GitHub Actions only.
- Hardware profile 1 targets Gateway 1 U6 only. Before assigning UART1 pins the application checks the factory MAC, current partition size and slot offset. These checks do not protect against flashing the wrong device. Never apply U6 images to U5 or use this profile for Gateway 2.
- U6 UART1 TX19 to U5 RX35, RX18 from U5 TX16, 115200 baud 8N1. No flow control. UART0/J7 remains separate. Only legacy advertising, no GATT connections, extended advertising, sensor decoder, WiFi, MQTT, application logging on the link or update handler.
- Original U6 layout reproduced for sizing only. Do not write the partition table or bootloader. The stock bootloader digest discrepancy, native startup behavior, OTA metadata and recovery are separate validation gates. Arduino startup and NimBLE can format NVS on two errors. The proposed link wrapper returns ESP_FAIL instead. Verify both callers in the ELF and under simulated failures before hardware use. This is not a general write lock.

## Wire v1

The shared headers in shared/ahrma use fixed arrays, little-endian fields and no Arduino APIs. Each frame has a version byte (1), type byte, nonzero U6 boot ID (u64), per-direction sequence (u32), payload length (u16, maximum 532), payload and CRC-32/ISO-HDLC (u32, same as zlib.crc32) over the preceding bytes. COBS encode, append a zero. Maximum 556 bytes on wire. A receiver must consume or copy the payload before calling feed again. Only Complete produces a usable frame. Session and message validation follow transport checks. An interrupted frame times out on the next byte after a gap over 200 ms. Drop until the next delimiter.

| Type | Payload |
| --- | --- |
| 01 HELLO | role 6, board 1, capabilities u32 (legacy + active), reset reason u16, build ID 20 bytes (all zero for this prototype), slot, self test |
| 02 HELLO_ACK | role 5, board 1, nonzero U5 boot ID u64, selected capabilities u32 (3), matching U6 session |
| 03 STATUS | mode, uptime ms, free heap, minimum heap (u32 each), depth and peak (u16), received, sent, dropped, unsupported, scan errors, UART errors and restarts (u32 each) |
| 10 ADV | timestamp ms u32, address in display order (6), address type, event type, signed RSSI, flags (bit 0 response, bit 1 active), ADV and response lengths, then both original blocks in order |

U6 sends HELLO every 2 s until paired and every 30 s thereafter. STATUS every 5 s bypasses the observation queue. A future U5 must first see two distinct matching valid HELLOs, then reply to each HELLO including keepalives. Reply only on the correct board and protocol. A boot ID is a correlation value, not authentication. No remote controls are accepted. ScanConfig and Result numbers are reserved. No legacy ACK. No ADV before a valid reply. A changed U5 boot ID clears queued records. After 65 s without a valid reply, restart the handshake. No retry of sensor data. Status mode 0 starting, 1 scanning, 3 error. UART errors include rejected frames. Sent means bytes handed to the UART, not confirmed by the peer.

Active scanning at 100/100 ms, response timeout 300 ms, no retained result list or duplicate filter. In NimBLE 2.5.0 NimBLEAdvertisedDevice::update appends a scan response without changing getAdvLength. Copy each callback immediately. No AD filtering. The stack may coalesce reports while awaiting a response. Counts reflect callbacks, not every over-the-air packet. An application ring holds 64 records, replaces the oldest on overload, and discards data older than 1 s. The callback never waits for UART. Startup failures retry after 1, 5 and 30 s when a scanner exists. The initial supervisor observes isScanning only. It cannot yet detect a wedged host task reporting active.

## Checks and next gates

- tests/ahrma004_reference.py is the offline Python wire reference. Its synthetic ADV has a 15-byte advertisement plus 14-byte response. Check the 67-byte expected frame in tests/ahrma004_wire.cpp. The latter is a future host CI fixture with assertions enabled, not a local build instruction.
- Before a build, implement a dedicated manual Actions target with a real build ID and run the C++ fixture in CI. Verify linker guard, partition sizes, IDF compatibility, queue memory, actual duplicates and AD/response split. Test wrong MAC and bad sessions, fragmented streams, overrun and reconnect using isolated fixtures first.
- Add a U5 receiver and replay tests before any hardware trial. U5 will own AD parsing, Theengs/EpicDrive, all filtering, MQTT and networking. Signed inactive-slot U6 updates remain a later stage gated on proven rollback and separate approval.

## U5 network prototype (supersedes the initial U6-only milestone)

The separate root environment ahrma-v21-u5-network inherits the Ahrma Ethernet settings and 16 MiB layout. It keeps ZgatewayBT for decoder, discovery and configuration support but excludes local scan tasks, GATT, NimBLE and Build 003 diagnostic commands. The earlier targets retain their scanner. No changes to GitHub workflows. Neither Build 004 firmware has been compiled or run.

U5 initially listens on UART2 RX35 only after verifying Gateway 1's factory MAC. Two different, increasing HELLOs with the same U6 identity and session within 40 seconds enable a protocol reply on TX16. Replies are also sent for subsequent HELLOs. This is automatic on deployment and distinct from the original ACK. Do not mix with the old diagnostic build. No OTA, arbitrary TX, scan configuration or legacy ACK. Boot IDs protect against accidental mixing, not malicious traffic. U5 never uses the local BLE radio as fallback.

The reader handles UART errors, framing, sequence wrap, stale sessions and queue pressure separately from decoding. The decoder drains 64 bounded observations, rejects stale (>1 s) or malformed reports and routes both AD blocks through the usual publication path. No deduplication by MAC alone. Multiple service fields produce separate messages. Build 003 JUMBO filters, Theengs and EpicDrive rules apply. Unsupported GATT commands log a warning. Scan timing settings do not control U6 in this prototype.

U6toMQTT/status schema 2 and U6toMQTT/availability are queued on state/session changes and every 30 s when processing is unlocked. Starting, online, degraded (15 s without STATUS), offline (30 s), waiting and fault refer to the link and scanner. The last snapshot may be coalesced during network loss. Correlate with U5 LWT and message age. Counters distinguish U6 drops, U5 framing, sequence gaps, rejected AD structures and queue failures. Build IDs are placeholders until CI integration.

Future CI should run both tests/ahrma004_wire.cpp and tests/ahrma004_u5.cpp with assertions enabled and exercise the real decoder libraries against synthetic MQTT fixtures. Check stack/heap, queue limits, MQTT reconnect, local-profile regressions, the NVS guard and binary dependencies before any hardware trial. For recovery retain the matching Build 003 U5 artifacts and original U6 backup. Never replace either without approval.

### U6 duplicate filter (local, after 4659ead)
Only the scanner loop owns the cache. After the age check and before allocating a UART sequence number, compare with the last successfully written observation for that address and address type. Compare event type, active flag, both lengths and all bytes. Ignore RSSI and time in the identity. Repeat suppression normally expires 5000 ms after capture of the forwarded report. Skips never extend it. Changes including A→B→A pass immediately. UART acceptance does not guarantee U5 receipt. The 128-entry cache evicts oldest first, resets on peer change, timeout or scanner restart, and uses at most 12 KiB plus one pending report. Filtering cannot prevent loss upstream in the scan ring.
Bypass both AD blocks for AH name or company bytes 2d 03, BeaconX / MOKO / Moko name prefixes, FEAB service data or 16-bit UUID lists and the measured BeaconX Pro address. Empty and structurally invalid input passes through. Other MOKO models lacking these markers may need additional identifiers. No change to UART v1. At a status snapshot, suppressed = received − sent − dropped − unsupported − depth (modulo 2^32). This is cumulative per U6 boot. The current U5 has no dedicated MQTT field for it. Never count these skips as UART drops.
Rollback: revert the local filter integration or use the previously verified U6 application from run 50086447138 after explicit authorization. Preserve bootloader and partitions.

### U6 local experiment after 84b7722
GPIO17 is enabled only after MAC and slot checks. Assume active high pending verification. Toggle every 125 ms on scanner/startup failure, every 500 ms while scanning without a peer. With a valid U5 session, light continuously except for 50 ms dips at least 250 ms apart after complete ADV writes to UART. This does not confirm MQTT delivery.

Eight or more completed ADV writes in a fixed one-second bucket extend the repeat window to 10 seconds for three seconds after the last qualifying write. This estimates traffic, not U5 queue depth. Exemptions and changed payloads still pass. Identical devices may update RSSI less often. No new queue or wire fields. Compare U5 stale fraction and useful reports per minute under comparable load before adopting the thresholds.

### U5 local performance and WiFi indicator experiment

Only the network target changes. Keep the 64-record FIFO, one-tick yield, 1000 ms stale limit, decoder selection, raw fields and bounded publish queue. Check tracker and BC08 timeouts at most once per 250 ms after valid reports. Classification uses 32 fixed slots keyed by model. A collision triggers a fresh lookup. A single service uses the original JSON document. Multiple services still get independent copies. Full MQTT payload logs move to TRACE.

The additional U5toMQTT/performance message follows scanner status, normally every 30 s. Each window ends when its report enters the local publish queue. Use uptime_ms deltas. processed counts valid advertisements submitted to processing, including filtered devices. expired counts stale samples. depth_peak samples remaining FIFO depth after dequeue. wait_ms includes expired samples. process_us covers processing including decoder and enqueue but excludes maintenance. decoder_us, maintenance_us and enqueue_us are means per call. Enqueue includes JUMBO enrichment and excludes network delivery. Durations are elapsed time including scheduling. Do not sum overlapping measurements.

Gateway 1 U5 only, GPIO13 follows WiFi association, HIGH connected and LOW disconnected, polled at most four times per second. GPIO14 and the Ethernet clock are unchanged. Physical mapping and polarity need visual confirmation. Roll back to the previously verified 4659ead U5 app if required. No U6 change needed.
