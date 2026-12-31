# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import stat
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from test_installer import inst

class Coldplug(unittest.TestCase):
    def test_preflight_and_install_both_modes(self):
        for direct in (False, True):
            with self.subTest(direct=direct), TemporaryDirectory() as d:
                dest = Path(d)
                for item in ("usr/lib/modules/6.18.68-l420-rc21/modules.dep",
                             "vendor/firmware/hi1105/pilot/wifi_cfg", "usr/lib/l420/setup"):
                    f = dest/item
                    f.parent.mkdir(parents=True, exist_ok=True)
                    f.touch()
                with patch.object(inst, "run"):
                    inst.unpack(dest, direct)
                rule = dest/"etc/modprobe.d/l420-coresight.conf"
                self.assertEqual(stat.S_IMODE(rule.stat().st_mode), 0o644)
                self.assertEqual([s for s in rule.read_text().splitlines() if not s.startswith("#")],
                                 ["blacklist coresight_replicator"])
                with self.assertRaises(FileExistsError):
                    inst.coldplug_policy(dest)

    def test_no_policy_via_symlink(self):
        with TemporaryDirectory() as d:
            dest = Path(d)
            (dest/"etc").mkdir()
            (dest/"etc/modprobe.d").symlink_to(dest)
            with self.assertRaises(ValueError):
                inst.coldplug_policy(dest)
            self.assertFalse((dest/"l420-coresight.conf").exists())
