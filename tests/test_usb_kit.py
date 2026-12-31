# SPDX-License-Identifier: GPL-2.0-only
import hashlib
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
I = ROOT / "installer"
spec = importlib.util.spec_from_file_location("download", I / "download.py")
kit = importlib.util.module_from_spec(spec)
spec.loader.exec_module(kit)


class USBKit(unittest.TestCase):
    def test_public_inputs(self):
        data = list(kit.inputs())
        self.assertEqual(len(data), 120)
        names = {name for _, name, _ in data}
        self.assertTrue({"kl_ufs_stage.ko", "kl26_lid.ko", "l420_bl.ko", "firefox.deb",
                         "mozilla.asc", "firefox-l10n-zh-cn.deb"} <= names)
        for _, name, url in data:
            self.assertTrue(url.startswith(("https://ports.ubuntu.com/ubuntu-ports/pool/",
                                            "https://packages.mozilla.org/apt/",
                                            "https://github.com/Gloridust/WowType/releases/download/",
                                            "https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/")))
        self.assertNotIn("packages/", (I / "components.lock").read_text())
        self.assertIn("Signed-By: /etc/apt/keyrings/l420-mozilla.asc", (I / "target").read_text())
        self.assertIn('firefox.desktop', (I / "desktop/software.gschema.override").read_text())
        self.assertNotIn('klvv-', (I / "desktop/software.gschema.override").read_text())

    def test_template_allowlist(self):
        names = (I/"runtime.files").read_text().splitlines()
        self.assertEqual(names, sorted(set(names)))
        for name in names:
            self.assertFalse(Path(name).is_absolute())
            self.assertNotIn("..", Path(name).parts)
            p = I / "runtime" / name
            self.assertTrue(p.is_file() and not p.is_symlink(), name)
            self.assertNotRegex(name, r"\.(log|key|pub|ko|nmconnection|deb|pyc)$")
        for name in ("lid/start", "ether/prepare-fw", "board/wifi-quiesce",
                     "gpu/load", "radio/radio-stop", "fp/l420-fprint.py"):
            self.assertIn(name, names)
        self.assertNotIn("copytree(", (I/"pack-runtime").read_text())

    def test_verified_input_and_corruption(self):
        with tempfile.TemporaryDirectory() as tmp, patch.object(kit.subprocess, "run") as run:
            top = Path(tmp)
            cache, bundled, dest = [top / name for name in ("cache", "bundled", "dest")]
            for folder in (cache, bundled, dest):
                folder.mkdir()
            data = b"example"
            item = (hashlib.sha256(data).hexdigest(), "file", "https://example.invalid/")
            (cache/"file").write_bytes(data)
            kit.fetch(item, cache, bundled, dest)
            self.assertEqual((dest/"file").read_bytes(), data)
            (bundled/"file").write_bytes(b"corrupt")
            with self.assertRaisesRegex(RuntimeError, "SHA256"):
                kit.fetch(item, cache, bundled, dest)
            run.assert_not_called()

    def test_no_writes_to_usb_or_existing_directory(self):
        script = ROOT / "make-usb"
        subprocess.run(["bash", "-n", script], check=True)
        with tempfile.TemporaryDirectory() as tmp:
            top = Path(tmp)
            existing = top / "important"
            existing.write_text("unchanged")
            res = subprocess.run([script, existing, existing, top], capture_output=True)
            self.assertNotEqual(res.returncode, 0)
            self.assertEqual(list(top.iterdir()), [existing])
            self.assertEqual(existing.read_text(), "unchanged")

    def test_sleep_policy_applies_to_both_modes(self):
        target = (I/"target").read_text()
        self.assertLess(target.index('80-l420-sleep.conf'), target.index("useradd -m"))
        self.assertIn("suspend-then-hibernate", target)
        self.assertIn("DAEMON_OPTS=\"-F 1 -s\"", target)
        self.assertIn("HandleLidSwitch=lock", (I/"desktop/80-l420-lid.conf").read_text())
