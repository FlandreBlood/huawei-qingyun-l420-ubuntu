# SPDX-License-Identifier: GPL-2.0-only
import ast
from pathlib import Path
import re
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[1]/"installer"
RUNTIME = ROOT/"runtime"


class BoardRuntime(unittest.TestCase):
    def test_templates(self):
        python = {"enroll", "read-cal", "local-cal", "pa-read"}
        for path in sorted(RUNTIME.rglob("*")):
            if not path.is_file():
                continue
            text = path.read_text().replace("@LOGIN@", "owner_01").replace(
                    "@ROOT_UUID@", "01234567-1234-1234-1234-123456789abc")
            with self.subTest(path=path):
                if path.suffix == ".py" or path.name in python:
                    ast.parse(text)
                elif not path.suffix and path.name not in {"expected","firmware21"}:
                    subprocess.run(["bash","-n"], text=True, input=text, check=True)
        ast.parse((ROOT/"pack-runtime").read_text())
        for path in ("setup","../tests/vm-install","../tests/vm-boot-direct"):
            subprocess.run(["bash","-n",ROOT/path],check=True)

    def test_components(self):
        names = set()
        for line in (ROOT/"components.lock").read_text().splitlines():
            digest, name = line.split()
            self.assertRegex(digest, r"^[a-f0-9]{64}$")
            self.assertIn(Path(name).parts[0], ("sound","gpu","fp","packages","radio"))
            self.assertNotIn("..", Path(name).parts)
            self.assertNotIn(name,names)
            self.assertNotRegex(name, r"(?i)\.(db|key|cred|log|nmconnection|pem|pcap)$")
            names.add(name)
        self.assertTrue({"radio/rfcomm.ko","fp/klvv_tee.ko","gpu/mod/panfrost.ko","gpu/pan/egl-test",
                         "sound/l420_pa.ko"} <= names)

    def test_no_device_state(self):
        for path in RUNTIME.rglob("*"):
            if path.is_file():
                with self.subTest(path=path):
                    self.assertNotRegex(path.read_text(), r"(?i)(?:/home/(?!@LOGIN@)|authorized_keys|"
                                        r"BEGIN .*PRIVATE KEY|\.nmconnection|load-nm|ssh-keygen|"
                                        r"(?:[a-f0-9]{2}:){5}[a-f0-9]{2}|"
                                        r"[a-f0-9]{8}-(?:[a-f0-9]{4}-){3}[a-f0-9]{12})")
        self.assertIn("MACWLAN.bin", (RUNTIME/"radio/read-cal").read_text())
        self.assertIn("MACBT.bin", (RUNTIME/"radio/read-cal").read_text())
        self.assertNotIn("NM_UNMANAGED", (RUNTIME/"ether/start").read_text())
        self.assertNotIn("ip addr add", (RUNTIME/"ether/start").read_text())
        self.assertIn("@LOGIN@", (RUNTIME/"fp/l420-fprint.py").read_text())

    def test_mode_separation(self):
        menu = (ROOT/"menu.cfg").read_text()
        self.assertEqual(re.findall("l420.mode=([a-z]+)", menu), ["check","install","full"])
        self.assertTrue(menu.startswith("set default=0\n"))
        self.assertIn("ERASE",menu)
        self.assertIn("L420_COMPONENTS", (ROOT/"pack-runtime").read_text())

    def test_early_graphics_and_cursor(self):
        target = (ROOT/"target").read_text()
        load = (RUNTIME/"gpu/load").read_text()
        self.assertIn("--groups=video,render ./egl-test kms", load)
        self.assertNotIn("--init-groups ./egl-test", load)
        self.assertIn("-G sudo,adm,plugdev ", target)
        self.assertIn(r"\nMUTTER_DEBUG_DISABLE_HW_CURSORS=1\n",target)
        self.assertIn(r"\nEnvironment=MUTTER_DEBUG_DISABLE_HW_CURSORS=1\n",target)
        subprocess.run(["bash","-n",ROOT/"target"],check=True)

    def test_audio_inputs(self):
        pack = (ROOT/"pack-runtime").read_text()
        self.assertEqual(set(re.findall(r'odm/etc/audio/nxp/([\w]+\.xml)', pack)), {
            "TAURUS_user_defined_scene.xml",
            "TAURUS_tfa9874_tfa9874_smartpa_algo.xml",
            "tfa9874_tfa9874_configs.xml"})
        self.assertLess(pack.index("if not extra:"), pack.index("odm/etc/audio/nxp/"))

    def test_kit_visibility_is_scoped(self):
        lines = (ROOT/"target").read_text().splitlines()
        rule, = [line for line in lines if 'UDISKS_IGNORE}="0"' in line]
        for token in ('SUBSYSTEM=="block"', 'DEVTYPE}=="partition"', 'ID_BUS}=="usb"',
                      'ATTRS{removable}=="1"', 'ID_PART_ENTRY_SCHEME}=="dos"',
                      'ID_PART_ENTRY_TYPE}=="0xef"', 'ID_FS_TYPE}=="vfat"',
                      'ID_FS_LABEL}=="L420KIT"'):
            self.assertIn(token,rule)
        self.assertTrue(any('KERNEL=="klstage", ENV{UDISKS_IGNORE}="1"' in s for s in lines))
