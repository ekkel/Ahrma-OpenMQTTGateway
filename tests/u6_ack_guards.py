"""Static regression checks only. No serial, network or firmware execution."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
HEADER = (ROOT / 'main/AhrmaU6.h').read_text()
MAIN = (ROOT / 'main/main.cpp').read_text()


class AckGuards(unittest.TestCase):
    def test_single_fixed_write(self):
        self.assertEqual(HEADER.count('uart_write_bytes('), 1)
        self.assertIn('ack[] = {0xff, 0xff, 2, 1, 3}', HEADER)
        self.assertIn('uart_write_bytes(port, ack, sizeof(ack))', HEADER)

    def test_order(self):
        body = HEADER.split('static void onVersion', 1)[1].split('static void sensor', 1)[0]
        offsets = [body.index(key) for key in ('Trial::Wait', 'available(true)',
                   'uart_set_pin', 'uart_write_bytes', 'uart_wait_tx_done',
                   'gpio_reset_pin', 'gpio_set_pull_mode', 'Trial::Sent')]
        self.assertEqual(offsets, sorted(offsets))
        self.assertIn('nvs_commit(handle) == ESP_OK', HEADER)

    def test_freshness_and_scope(self):
        for key in ('ESP_MAC_WIFI_STA', 'strcmp(payload, challenge)', 'issued >= 60000',
                    'requested >= 2000', 'memcmp(frame + 4, "1.4", 3)', 'Trial::Drain'):
            self.assertIn(key, HEADER)
        self.assertIn('EpicDrive/AHRMA_08048/commands/U6ack', MAIN)
        self.assertEqual(HEADER.count('onVersion(online);'), 1)
        self.assertLess(HEADER.index('if (sum =='), HEADER.index('onVersion(online);'))

    def test_opt_in(self):
        env = (ROOT / 'environments.ini').read_text()
        self.assertEqual(env.count('-DAHRMA_U6_ACK_TRIAL'), 1)
        self.assertIn('-DAHRMA_U6_ACK_TRIAL', env.split('[env:ahrma-gateway-v2-u6-ack]')[1])


if __name__ == '__main__':
    unittest.main()
