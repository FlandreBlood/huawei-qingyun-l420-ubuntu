# SPDX-License-Identifier: GPL-2.0-only
import tempfile
import unittest
from pathlib import Path
from tools import probe


class ProbeTests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.sys = Path(temp.name)
        dt = self.sys / "firmware/devicetree/base"
        dt.mkdir(parents=True)
        self.product = self.sys / "class/dmi/id/product_name"
        self.product.parent.mkdir(parents=True)
        self.product.write_bytes(probe.MODEL + b"\n")
        (dt / "model").write_bytes(probe.SOC + b"\0")
        (dt / "compatible").write_bytes(b"vendor,other\0" + probe.COMPAT + b"\0")
        self.board = dt / "board_id"
        self.board.write_bytes(probe.BOARD.to_bytes(4, "big"))

    def test_l420(self):
        self.assertTrue(all(probe.check(self.sys, "aarch64").values()))

    def test_other_arch(self):
        self.assertFalse(all(probe.check(self.sys, "x86_64").values()))

    def test_other_board(self):
        self.board.write_bytes(b"\0" * 4)
        self.assertFalse(all(probe.check(self.sys, "aarch64").values()))

    def test_missing_or_wrong_model(self):
        self.product.write_bytes(b"HUAWEI QingYun L460")
        self.assertFalse(all(probe.check(self.sys, "arm64").values()))
        self.product.unlink()
        self.assertFalse(all(probe.check(self.sys, "arm64").values()))
