# Ahrma V2.1 Build 007

Local development from refs/tags/ahrma-build-006 (1558cc0). Only manual GitHub Actions
on branch ahrma-build-007 is intended to build U5, U6 and the host tests.
No automatic flash or deployment. The UART protocol and scanner behaviour are unchanged.

## Recovery

The U5 profile enables AHRMA_RECOVERY. Ethernet with a lease takes priority.
A configured unit with a saved station profile tries WiFi without entering the
configuration portal when the AP is down. Keep the existing onboarding path for
unconfigured units. WiFi retry intervals are 5, 10, 20 and then 30 seconds.
Broker failures use 1, 2, 4, 8, 16 and then 30 seconds. Intervals exclude socket
and TLS connection time. Existing configuration trial rollback remains active.
An alternative validated broker may be selected in memory after repeated failures.
A route change invalidates the socket. Retry timers use unsigned elapsed time.

After a broker connection, expect U5toMQTT/recovery under the gateway base topic
after at least five seconds and once the queue is below four entries.
boot_id is a per-start identifier. reset_reason is the ESP reset code.
first_mqtt_ms and connected_ms measure time since startup. wifi_attempts counts
explicit starts, path_changes counts transitions away from an active path.
mqtt_failures, mqtt_connects and publish_failures are cumulative per boot.
The queue is bounded and volatile. Outages can lose telemetry, including alarms.
No durable replay or guarantee of delivery. Socket operations can still block.

## Multiple gateways

Use one verified pair of U5 and U6 factory MACs per V2.1 unit in shared/ahrma/Boards.h.
An unknown or ambiguous identity fails the role check. It gates U5 UART and WiFi LED
and U6 scanner startup. It does not authenticate the UART peer or protect against
flashing the wrong image. Only the original test pair is approved.
Provision each gateway separately. Keep the saved MQTT name unique per broker.
Never clone a configured flash image. Existing explicit names override defaults.
The provisioning SSID uses AHRMA_ plus twelve MAC digits. The WiFi and ArduinoOTA
hostname uses ahrma- plus twelve lowercase digits, including Ethernet-first boots.

## Validation and rollback

After CI and separate permission, test Gateway 1 alone. Compare cold power-on,
software reset, delayed DHCP, AP loss, broker unavailable at boot and during use,
and Ethernet removal/return. Record boot ID, reset cause, retries, route, time to
first MQTT, queue counters, heap, BLE age and U6 session. Verify no reboot loop,
discovery and command subscriptions recover, and web/OTA access returns.
Check the new hostnames and unchanged MQTT topic. Verify JUMBO and MOKO.
Use synthetic pairs in CI. A second physical unit requires separate approval.
Rollback U5 only with the verified 1558cc0 application after permission.
