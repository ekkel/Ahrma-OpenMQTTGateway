# Ahrma Build 005 — U5 decoder

Local development from tag `ahrma-build-004` (d3d450f). The installed U6 scanner,
its filter, UART protocol, U5 queue limits and one-second deadline are unchanged.

## Selection

The manual Build 005 workflow prepares TheengsDecoder v2.5.0 in an ignored
directory. The SHA-256 pin, model count and source anchors must match. Only
`ahrma-v21-u5-network-005` uses that generated library. Keep the upstream
license with the local source and regenerate from the pinned archive in CI.

For each model in upstream order the generated code checks necessary conditions
on fields, lengths, substrings and offsets. UUIDs may start with 0x. It keeps
all top-level OR alternatives, leaves AND suffixes to the original matcher and
only tests first-field availability for the two nested rules. Uncertain predicates
pass through. A surviving model still undergoes full Theengs parsing, matching
and extraction. Preserve model indices, first-match order and the second pass
after decryption. String-based tracker tag lookup uses the first definition for
each model ID, including duplicated IDs.

After address/list and RSSI filters, AH advertisements in the EpicDrive address
range with company bytes 2d03 and no service data can use the direct path.
It requires normal raw publication, no external decoder, presence or sensors-only
mode, no possible Theengs match and successful existing EpicDrive validation.
Preserve rawpayload, original manufacturer field order, flags and battery
confirmation status. On ambiguity or insufficient space, resume the normal
path. A rejected queue write counts once and is never retried as another message.

## Performance

Use the existing U5toMQTT/performance window and U6toMQTT/status snapshots.
The additional counters cover indexed decoder calls, including retries.
The direct eligibility check is excluded from the model counters.

| Field | Meaning |
| --- | --- |
| models_checked, models_parsed | Models visited and full JSON parse attempts |
| model_hits, parse_errors | Matched definitions and parse failures |
| select_ms | Total selection time including setup and document allocation |
| parse_ms, match_ms, extract_ms | Total time spent in each decoder phase per window |
| epic_direct, epic_us | Direct validated messages before enqueue and mean direct preparation time in microseconds |

All times include scheduling. Phase totals are truncated to milliseconds.
Use processed divided by elapsed uptime and delta stale divided by delta sent.
Compare equal input rates and sensor mixes. Check queue failures as well as
stale counts since accelerated decoding can increase MQTT pressure.

## Verification and rollback

CI compares return values, full JSON and tracker tags from stock and indexed
decoders against 567 upstream inputs and six additional inputs. It also checks
a valid and an inconsistent EpicDrive pair. This host test does not exercise
the device queue, network or embedded memory limits. The manual Build 005 matrix
contains only U5 and tests. The Build 004 matrix stays intact.

Before rollout verify raw and decoded JUMBO and MOKO messages, service variants,
unknown devices, observed throughput, memory, uptime and recovery from MQTT loss.
For rollback use the previously verified U5 d3d450f application from run 13 with
separate installation approval. Leave U6 unchanged.
