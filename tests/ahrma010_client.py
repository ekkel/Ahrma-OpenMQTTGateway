"""Offline checks. No serial, network, signing key or device required."""
import hashlib
from pathlib import Path
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import ahrma010 as client


class Update(unittest.TestCase):
    def test_011_slot_guard(self):
        old = dict(slot=1, phase="idle", elf=client.BASE011)
        target = bytes([11])*32
        client.guard011("stage", old, target)
        for state in (dict(old, slot=0), dict(old, elf=target), dict(old, phase="locked")):
            with self.assertRaises(ValueError):
                client.guard011("stage", state, target)
        with self.assertRaises(ValueError):
            client.guard011("restore", old, target)

    def test_011_trial_evidence(self):
        target = bytes([11])*32
        trial = dict(slot=0, phase="trial", last="health", elf=target)
        old = dict(slot=1, phase="idle", last="reverted", elf=client.BASE011)
        check = client.Recovery011(target)
        self.assertFalse(check.observe(trial, 5))
        self.assertFalse(check.observe(trial, 85))
        self.assertTrue(check.observe(old, 95))
        for bad in (old, dict(trial, phase="idle"), dict(trial, elf=client.BASE011),
                    dict(old, last="ok"), dict(old, phase="locked")):
            with self.assertRaises(RuntimeError):
                client.Recovery011(target).observe(bad, 2)
        early = client.Recovery011(target)
        early.observe(trial, 5)
        with self.assertRaises(RuntimeError):
            early.observe(old, 12)

    def test_envelope(self):
        raw = bytearray(89)
        raw[88] = 10
        raw[4:8] = (496).to_bytes(4, "little")
        self.assertEqual(client.decode(raw)["offset"], 496)
        with self.assertRaises(ValueError):
            client.decode(raw[:-1])
        raw[0] = 4
        with self.assertRaisesRegex(RuntimeError, "signature"):
            client.decode(raw)

    def test_resume_and_final_short_block(self):
        data = bytes(1001)
        nonce = bytes(range(16))
        digest = hashlib.sha256(data).digest()
        initial = dict(phase="writing", nonce=nonce, offset=496, digest=digest)
        responses = [dict(initial, offset=992), dict(initial, offset=1001),
                     dict(initial, phase="verified", offset=1001)]
        with patch.object(client, "exchange", side_effect=responses) as tx:
            self.assertEqual(client.stage(data, digest, initial)["phase"], "verified")
            self.assertEqual([x.args[0] for x in tx.call_args_list],
                             [client.packet(2, nonce, 496, bytes(496)),
                              client.packet(2, nonce, 992, bytes(9)),
                              client.packet(3, nonce)])

    def test_wrong_ack_or_manifest(self):
        s = dict(phase="writing", nonce=bytes(16), offset=0, digest=bytes(32))
        with patch.object(client, "exchange", return_value=s) as tx:
            with self.assertRaises(ValueError):
                client.stage(bytes(1001), bytes(32), s)
            self.assertEqual(tx.call_count, 1)
            with self.assertRaises(ValueError):
                client.stage(bytes(1001), bytes([1])*32, s)
            self.assertEqual(tx.call_count, 1)

    def test_no_blind_reactivation(self):
        with patch.object(client.subprocess, "run") as call:
            call.return_value.returncode = 22
            for op in (4, 6):
                with self.assertRaises(TimeoutError):
                    client.exchange(client.packet(op, bytes(16)))
            self.assertEqual(call.call_count, 2)

    def test_bad_image(self):
        for size in (0, 320, 4096, 0x330001):
            with self.assertRaises(ValueError):
                client.inspect(bytes(size))


if __name__ == "__main__":
    unittest.main()
