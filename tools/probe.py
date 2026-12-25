#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Read-only platform gate. Never dump DMI, OF blobs or disk/network IDs."""
from pathlib import Path
import platform

MODEL = b"HUAWEI QingYun L420 KLVV-W5821D"
SOC = b"HUAWEI Kirin 9006C"
COMPAT = b"hisilicon,baltimore"
BOARD = 0x233D93


def read(path):
    try:
        return path.read_bytes()
    except OSError:
        return b""


def check(root=Path("/sys"), arch=None):
    dt = root / "firmware/devicetree/base"
    return {
        "ARM64": (arch or platform.machine()) in ("arm64", "aarch64"),
        "L420 KLVV-W5821D": read(root / "class/dmi/id/product_name").strip() == MODEL,
        "Kirin 9006C": read(dt / "model").rstrip(b"\0") == SOC,
        "Baltimore": COMPAT in read(dt / "compatible").split(b"\0"),
        "board revision": read(dt / "board_id")[:4] == BOARD.to_bytes(4, "big"),
    }


def main():
    results = check()
    for label, ok in results.items():
        print(f"{'OK' if ok else 'STOP':4}  {label}")
    if not all(results.values()):
        print("Unsupported or incomplete hardware report. Do not load or install.")
        return 1
    print("Platform matches. UFS, firmware and peripherals still require validation.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
