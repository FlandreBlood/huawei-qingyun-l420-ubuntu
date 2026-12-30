# SPDX-License-Identifier: GPL-2.0-only
import contextlib
import importlib.util
import io
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("installer_module", ROOT / "installer/install.py")
inst = importlib.util.module_from_spec(spec)
with patch.object(sys, "path", [str(ROOT / "tools"), *sys.path]):
    spec.loader.exec_module(inst)


class InstallerGuards(unittest.TestCase):
    def test_wrong_board(self):
        with patch.object(inst.probe, "check", return_value={"ARM64": True, "board": False}):
            with self.assertRaisesRegex(ValueError, "board"):
                inst.identify()

    def test_already_installed_is_rejected(self):
        with patch.object(inst.u, "from_path", return_value="0103" + "ab"*44):
            with self.assertRaisesRegex(ValueError, "five-partition"):
                inst.inspect("/nonexistent")

    def test_rollback_files(self):
        with tempfile.TemporaryDirectory() as path, contextlib.ExitStack() as stack:
            top = Path(path)
            (top / "grub").mkdir()
            (top / "grub/grub.cfg").write_text("source $prefix/custom.cfg\n")
            for name, dest in dict(BOOT=top, DATA=top, BOOTDIR=top/"bootdir",
                                   FOLDER=top/"filedir", MENU=top/"grub/custom.cfg").items():
                stack.enter_context(patch.object(inst, name, dest))
            stack.enter_context(patch.object(inst, "room", return_value=40 << 30))
            inst.free_paths()
            for item in (inst.BOOTDIR, inst.FOLDER, inst.MENU):
                item.symlink_to(top / "missing")
                with self.assertRaisesRegex(ValueError, "overwrite"):
                    inst.free_paths()
                item.unlink()
            with patch.object(inst, "room", return_value=35 << 30):
                with self.assertRaisesRegex(ValueError, "GiB"):
                    inst.free_paths()
            (top / "grub/grub.cfg").write_text("no hook")
            with self.assertRaisesRegex(ValueError, "hook"):
                inst.free_paths()

    def test_grub_parameters(self):
        ident = "01234567-89ab-cdef-0123-456789abcdef"
        token = "0105" + "cd"*44
        cfg = inst.menu(ident, token, ident)
        self.assertIn("l420.volume=" + token, cfg)
        self.assertIn("l420.rootid=" + ident.replace("-", ""), cfg)
        for bad in ("0103" + token[4:], token + "\nreboot", token[:-1]):
            with self.assertRaises(ValueError):
                inst.menu(ident, bad, ident)
        with self.assertRaises(ValueError):
            inst.menu(ident + " x", token, ident)

    def test_no_power(self):
        with patch.object(inst, "identify", return_value="fake"), \
             patch.object(inst, "inspect", return_value="profile"), \
             patch.object(inst, "power", return_value=False), patch.object(inst, "run") as run:
            with self.assertRaisesRegex(ValueError, "power"):
                inst.install("fake", "profile", "", "")
            run.assert_not_called()

    def test_no_install_on_check_or_cancel(self):
        for mode in ("check", "", "install"):
            with contextlib.ExitStack() as s:
                for name, value in dict(identify=Path("/dev/fake"), inspect="fake",
                                        free_paths=None, power=True, preflight=None, prompt_secret="fake",
                                        output="squashfs").items():
                    s.enter_context(patch.object(inst, name, return_value=value))
                s.enter_context(patch.object(inst.os, "geteuid", return_value=0))
                s.enter_context(patch.object(inst.os, "getppid", return_value=1))
                s.enter_context(patch.object(inst, "mounted", side_effect=lambda *a: contextlib.nullcontext()))
                s.enter_context(patch.object(Path, "read_text", return_value="l420.mode=" + mode))
                s.enter_context(patch.object(inst.u, "from_path", return_value="0105" + "ab"*44))
                ask = s.enter_context(patch("builtins.input", side_effect=("vmuser", "NO")))
                apply = s.enter_context(patch.object(inst, "install"))
                s.enter_context(contextlib.redirect_stdout(io.StringIO()))
                inst.main()
                apply.assert_not_called()
                self.assertEqual(ask.call_count, 2 if mode == "install" else 0)

    def test_media(self):
        menu = (ROOT / "installer/menu.cfg").read_text()
        self.assertTrue(menu.startswith("set default=0"))
        self.assertLess(menu.index("l420.mode=check"), menu.index("l420.mode=install"))
        for item in ("usb-init", "root-init", "build", "assemble", "target"):
            subprocess.run(["bash", "-n", ROOT / "installer" / item], check=True)
        packages = (ROOT / "installer/packages.lock").read_text().splitlines()
        self.assertEqual(len(packages), 44)
        for line in packages:
            sha, name, url = line.split()
            self.assertRegex(sha, "^[0-9a-f]{64}$")
            self.assertNotIn("/", name)
            self.assertTrue(url.startswith(("https://ports.ubuntu.com/ubuntu-ports/pool/",
                                            "https://github.com/Gloridust/WowType/releases/download/")))
