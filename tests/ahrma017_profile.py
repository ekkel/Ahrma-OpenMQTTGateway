"""Offline profile and wiring checks. No PlatformIO or hardware."""
from pathlib import Path
import configparser
import re
import unittest

root = Path(__file__).resolve().parents[1]
env = configparser.ConfigParser(interpolation=None, strict=False)
env.read_string((root/'environments.ini').read_text())
profile = 'env:ahrma-v21-u5-hybrid-017'
workflow = (root/'.github/workflows/ahrma-build.yml').read_text()
main = (root/'main/main.cpp').read_text()

def flags(name):
    value = env[name]['build_flags']
    return set(re.findall(r'-D(\w+)',value)).union(*(
        flags(parent) for parent in re.findall(r'\$\{(env:[^.}]+)\.build_flags\}', value)))

class Hybrid(unittest.TestCase):
    def test_scanner(self):
        f = flags(profile)
        self.assertTrue({'ZgatewayBT','AHRMA_HYBRID_016','AHRMA_HYBRID_017',
                         'AHRMA_U6_RX_DIAGNOSTICS','AHRMA_EPICDRIVE_DECODER'} <= f)
        self.assertFalse({'AHRMA_UPDATE_U5','AHRMA_U5_NETWORK','AHRMA_U6_ACK_TRIAL',
                          'AHRMA_RC012','ZgatewaySERIAL'} & f)
        for lib in ('libraries.ble','symlink://.ahrma005/TheengsDecoder'):
            self.assertIn(lib,env[profile]['lib_deps'])

    def test_common_services(self):
        common = flags(profile) & flags('env:ahrma-v21-u5-network-012')
        self.assertTrue({'ESP32_ETHERNET','AHRMA_RECOVERY','AHRMA_U5_INDEX',
                         'AHRMA_QUEUE_TIMING','ETH_CLK_MODE','ETH_PHY_TYPE'} <= common)
        self.assertIn('if (jsonDispatch(data)) {',main)
        self.assertIn('hybridPublished(data);',main)
        self.assertIn('updateAhrmaWifiLed();',main)
        self.assertIn('0x34,0x86,0x5d,0x22,0x1b,0xf0',
                      (root/'main/AhrmaU5Profile.h').read_text())

    def test_ci(self):
        self.assertIn(profile[4:],workflow)
        self.assertIn('ahrma017_storage.cpp',workflow)
        self.assertIn('G3-U5-017',workflow)
        self.assertNotIn("github.ref != 'refs/heads/ahrma-build-017' || matrix.target == 'tests'",workflow)

if __name__ == '__main__':
    unittest.main()
