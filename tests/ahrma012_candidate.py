"""Exercise the RC012 gate with synthetic data, without building firmware."""
import sys
import unittest
from pathlib import Path
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "scripts"))
import ahrma012 as rc


class Candidate(unittest.TestCase):
    @patch.object(rc, "inspect")
    def test_role_and_layout(self, inspect):
        for role, other in (("u5", "u6"), ("u6", "u5")):
            prefix = bytes(176) + bytes(range(32))
            image = prefix + rc.MARKERS[role]
            rc.verify(role, image, prefix[176:], rc.LAYOUT[role])
            inspect.assert_called_once_with(image, role)
            inspect.reset_mock()
            for bad in (prefix, prefix + rc.MARKERS[other],
                        image + rc.MARKERS[other], image + rc.TEST011):
                with self.assertRaises(ValueError):
                    rc.verify(role, bad, prefix[176:], rc.LAYOUT[role])
            with self.assertRaises(ValueError):
                rc.verify(role, image, bytes(32), rc.LAYOUT[role])
            with self.assertRaises(ValueError):
                rc.verify(role, image, prefix[176:], rc.LAYOUT[other])
            inspect.assert_not_called()


if __name__ == "__main__":
    unittest.main()
