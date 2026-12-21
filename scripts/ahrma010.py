"""Gateway 1 U6 only. Offline inspection by default, explicit operations for writes."""
import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import time

ROOT = Path.home() / ".config/ahrma"
ROLE = b"AHRMA-G1-U6-OTA-V1\0"
URL = "http://192.168.50.88/u6-update"
CHUNK = 496
PHASES = "idle writing verified restarting trial locked".split()
CODES = ("ok format nonce busy signature layout begin offset conflict flash incomplete hash "
         "image boot timeout cancelled journal health reverted").split()


def inspect(data, role="u6"):
    size, flash, marker = ((0x330000, 3, ROLE) if role == "u6" else
                           (0x640000, 4, b"/u6-update\0"))
    if not (320 <= len(data) <= size and data[0] == 0xe9 and data[3] >> 4 == flash
            and data[12:14] == bytes(2) and data[23] == 1
            and data[32:36] == bytes.fromhex("3254cdab") and marker in data
            and data[176:208] != bytes(32)
            and hashlib.sha256(data[:-32]).digest() == data[-32:]):
        raise ValueError("Invalid ESP32 image, role, flash size or validation hash")
    if role == "u6":
        key = Path(__file__).resolve().parents[1] / "u6/src/UpdateKey010.h"
        import re
        der = bytes.fromhex("".join(re.findall(r"0x([a-f0-9]{2})", key.read_text())))
        if len(der) != 91 or der not in data:
            raise ValueError("Image lacks expected Gateway 1 verification key")
    return hashlib.sha256(data).digest()


def packet(op, nonce, pos=0, payload=b""):
    if len(nonce) != 16:
        raise ValueError("Bad nonce")
    return bytes([op]) + nonce + struct.pack("<I", pos) + payload


def signed(op, nonce, size, digest):
    if op not in (1, 4, 6) or len(digest) != 32:
        raise ValueError("Invalid manifest")
    body = packet(op, nonce, size, digest)
    key = ROOT / "u6-g1-010.pem"
    if key.stat().st_mode & 0o077:
        raise PermissionError("Signing key permissions too broad")
    signature = subprocess.run(["openssl", "dgst", "-sha256", "-sign", str(key)],
                               input=ROLE+body, capture_output=True, check=True).stdout
    return body + signature


def decode(raw):
    if len(raw) != 89 or raw[88] != 10 or raw[1] >= len(PHASES) or raw[2] > 1 or raw[3] >= len(CODES):
        raise ValueError("Invalid U6 response")
    if raw[0]:
        raise RuntimeError("U6: " + (CODES[raw[0]] if raw[0] < len(CODES) else "unknown"))
    return dict(phase=PHASES[raw[1]], slot=raw[2], last=CODES[raw[3]],
                offset=int.from_bytes(raw[4:8], "little"), nonce=raw[8:24],
                elf=raw[24:56], digest=raw[56:88])


def exchange(body=b"\0"):
    for attempt in range(3):
        result = subprocess.run(["curl", "-q", "--digest", "--netrc-file",
                                 str(ROOT/"gateway.netrc"), "--noproxy", "*",
                                 "-fsS", "--max-time", "8", "-H", "Content-Type: text/plain",
                                 "--data-binary", "@-", URL],
                                input=body.hex().encode(), capture_output=True)
        if not result.returncode:
            return decode(bytes.fromhex(result.stdout.decode("ascii")))
        if body[0] in (4, 6):
            raise TimeoutError("Activation response lost. Check status before any retry.")
        time.sleep(0.5 * (attempt+1))
    raise TimeoutError("Gateway 1 did not confirm the command")


def stage(data, digest, state):
    nonce = state["nonce"]
    if state["phase"] == "idle":
        state = exchange(signed(1, nonce, len(data), digest))
    if state["digest"] != digest or state["nonce"] != nonce:
        raise ValueError("Different transfer")
    if state["phase"] == "writing":
        pos = state["offset"]
        if pos > len(data) or (pos != len(data) and pos % CHUNK):
            raise ValueError("Bad resume offset")
        while pos < len(data):
            block = data[pos:pos+CHUNK]
            reply = exchange(packet(2, nonce, pos, block))
            pos += len(block)
            if (reply["offset"] != pos or reply["nonce"] != nonce or
                    reply["phase"] != "writing" or reply["digest"] != digest):
                raise ValueError("Block not confirmed")
            if pos % (CHUNK*128) == 0:
                print(pos, "/", len(data), flush=True)
        state = exchange(packet(3, nonce))
    if (state["phase"] != "verified" or state["digest"] != digest or
            state["offset"] != len(data) or state["nonce"] != nonce):
        raise ValueError("No matching verified image")
    return state


def show(s):
    print(s["phase"], "app", s["slot"], "offset", s["offset"],
          "last", s["last"], "ELF", s["elf"].hex(), "transfer", s["digest"].hex())


TEST011 = b"AHRMA-G1-ROLLBACK-TEST-011\0"
BASE011 = bytes.fromhex("880ab695eb48c24a967a6ede384539e84d58bdfc6a5ffe3310f17e5a4c9b5402")


def guard011(action, state, target):
    if (action not in ("stage", "activate") or state["slot"] != 1
            or state["elf"] != BASE011 or target == BASE011
            or state["phase"] not in ("idle", "writing", "verified")):
        raise ValueError("011 requires Gateway 1 U6 010.1 running in app1")


class Recovery011:
    def __init__(self, target):
        self.target = target
        self.first = self.latest = None

    def observe(self, state, now):
        if state["phase"] == "restarting" and self.first is None:
            return False
        if (state["slot"] == 0 and state["phase"] == "trial"
                and state["elf"] == self.target and state["last"] == "health"):
            if self.first is None:
                self.first = now
            self.latest = now
            return False
        if (state["phase"] == "idle" and state["slot"] == 1
                and state["elf"] == BASE011 and state["last"] == "reverted"):
            if self.first is None or self.latest - self.first < 75:
                raise RuntimeError("Fallback seen, insufficient evidence of the 90 s timeout")
            return True
        raise RuntimeError("Unexpected trial state. Stop and inspect both slots.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices="inspect status stage activate restore cancel".split())
    parser.add_argument("image", nargs="?", type=Path)
    parser.add_argument("--role", choices=["u5", "u6"], default="u6")
    parser.add_argument("--sha256")
    parser.add_argument("--rollback-test-011", action="store_true",
                        help="Explicitly allow the negative trial in app0 only")
    args = parser.parse_args()
    action = args.action
    if action != "inspect" and args.role != "u6":
        parser.error("Remote commands target U6 only")
    if action not in ("status", "cancel"):
        if not args.image:
            parser.error("Missing image")
        data = args.image.read_bytes()
        digest = inspect(data, args.role)
        negative = TEST011 in data
        if action == "inspect":
            if negative:
                print("WARNING: 011 negative trial, automatic fallback expected")
            print(args.role, len(data), digest.hex())
            if args.role == "u6":
                print("U6 ELF SHA256", data[176:208].hex())
                print("U6toMQTT/status build", data[176:196].hex())
            return
        if negative != args.rollback_test_011 or (negative and action == "restore"):
            parser.error("Test marker and --rollback-test-011 must match. Never restore a test image.")
        if digest.hex() != args.sha256:
            parser.error("Provide the independently verified --sha256 of the entire image")
    state = exchange()
    show(state)
    if action == "status":
        return
    if action == "cancel":
        show(exchange(packet(5, state["nonce"])))
        return
    if args.rollback_test_011:
        guard011(action, state, data[176:208])
    if action == "stage":
        show(stage(data, digest, state))
        return
    if action == "activate":
        if state["phase"] != "verified" or state["digest"] != digest or state["offset"] != len(data):
            parser.error("First stage and verify this image")
    elif state["phase"] != "idle":
        parser.error("Restore requires idle")
    try:
        answer = exchange(signed(4 if action == "activate" else 6,
                                 state["nonce"], len(data), digest))
        if answer["phase"] != "restarting":
            raise RuntimeError("Activation was not confirmed")
    except TimeoutError:
        print("Activation response missing, checking boot without resending")
    recovery = Recovery011(data[176:208]) if args.rollback_test_011 else None
    deadline = time.monotonic()+130
    while time.monotonic() < deadline:
        time.sleep(4)
        try:
            after = exchange()
        except TimeoutError:
            continue
        show(after)
        if recovery:
            if recovery.observe(after, time.monotonic()):
                print("011 automatic return to 010.1 app1 observed. Verify MQTT and BLE.")
                return
            continue
        if after["phase"] == "idle" and after["slot"] != state["slot"] and after["elf"] == data[176:208]:
            return
        if after["phase"] == "locked" or after["last"] == "reverted":
            raise RuntimeError("Trial failed or rolled back")
    raise TimeoutError("Target boot not confirmed. Inspect status and serial recovery.")


if __name__ == "__main__":
    main()
