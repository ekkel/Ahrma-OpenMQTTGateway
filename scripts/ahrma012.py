"""Offline RC012 artifact gate. No device or signing credentials required."""
import argparse
import hashlib
from pathlib import Path

from ahrma010 import TEST011, inspect

# Exact partition images from the verified 57d1a33 artifacts.
LAYOUT = {
    "u5": "96dbd24e2ff5f91c588439b6e87d36bc6e7e7e53c3fe511bc77f04d01c22a434",
    "u6": "f847fbb42780b47e31b109c26586d84f0518292d514901fb58610e397c55db14",
}
MARKERS = {role: f"AHRMA-G1-{role.upper()}-RC012\0".encode() for role in LAYOUT}


def verify(role, image, elf_hash, layout_hash):
    if role not in LAYOUT or layout_hash != LAYOUT[role]:
        raise ValueError("Unexpected partition layout")
    if TEST011.rstrip(b"\0") in image:
        raise ValueError("Negative trial image")
    if [r for r, marker in MARKERS.items() if marker in image] != [role]:
        raise ValueError("Missing or conflicting RC012 role")
    if image[176:208] != elf_hash:
        raise ValueError("ELF mismatch")
    return inspect(image, role)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("role", choices=LAYOUT)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    root = args.directory
    digest = verify(args.role, (root / "firmware.bin").read_bytes(),
                    hashlib.sha256((root / "firmware.elf").read_bytes()).digest(),
                    hashlib.sha256((root / "partitions.bin").read_bytes()).hexdigest())
    print("RC012", args.role, digest.hex())
