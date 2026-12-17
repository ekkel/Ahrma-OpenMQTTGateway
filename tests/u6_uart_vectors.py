"""Independent Python reference for the temporary RX-only diagnostics."""
import unittest


def packet(body):
    return b'\xff\xff' + body + bytes([sum(body) & 255])


VERSION = bytes.fromhex('ff ff 05 7f 31 2e 34 17')
SENSOR = packet(bytes.fromhex('0d 04 02 00 00 ff ff 01 47 00 00 64 f4'))


def parse(chunks):
    pending = bytearray()
    for chunk in chunks:
        for byte in chunk:
            pending.append(byte)
            while pending:
                if pending[0] == 255 and (len(pending) == 1 or pending[1] == 255):
                    if len(pending) < 3:
                        break
                    kind = {5: 127, 13: 4}.get(pending[2])
                    if kind and (len(pending) < 4 or pending[3] == kind):
                        if len(pending) < pending[2] + 3:
                            break
                        if pending == packet(pending[2:-1]):
                            yield bytes(pending)
                            pending.clear()
                            break
                del pending[0]
            assert len(pending) < 16


class UartVectors(unittest.TestCase):
    def test_splits(self):
        stream = VERSION + SENSOR + SENSOR
        for split in range(len(stream) + 1):
            self.assertEqual(list(parse([stream[:split], stream[split:]])),
                             [VERSION, SENSOR, SENSOR])

    def test_corruption(self):
        for frame in (SENSOR, VERSION):
            for i in range(len(frame)):
                damaged = bytearray(frame)
                damaged[i] ^= 1
                self.assertEqual(list(parse([damaged, SENSOR])), [SENSOR])

    def test_resync(self):
        for length in range(len(SENSOR)):
            self.assertEqual(list(parse([b'noise' + b'\xff' * 33, SENSOR[:length], SENSOR])),
                             [SENSOR])

    def test_unknown_type_and_length(self):
        for length in range(256):
            self.assertEqual(list(parse([packet(bytes([length, 9])), VERSION])), [VERSION])

    def test_version_burst(self):
        result = list(parse([VERSION * 5000, SENSOR]))
        self.assertEqual(result.count(VERSION), 5000)
        self.assertEqual(result[-1], SENSOR)


if __name__ == '__main__':
    unittest.main()
