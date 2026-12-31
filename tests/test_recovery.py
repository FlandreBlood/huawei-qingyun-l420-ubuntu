# SPDX-License-Identifier: GPL-2.0-only
import contextlib
import io
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_installer import inst, ROOT
from test_full_install import full

with patch.object(sys, "path", [str(ROOT/"tests"), str(ROOT/"tools"), *sys.path]), \
     patch.dict(sys.modules, {"install": inst, "full": full}):
    import legacy_resume as resume


class Resume(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.top = Path(temp.name)
        self.base = self.top/"base"
        self.target = self.top/"target"
        for folder in [self.base, self.target]:
            for name in resume.BASE:
                (folder/name).mkdir(parents=True)
            for name in ["usr/lib", "usr/bin", "var/lib/dpkg", "usr/sbin"]:
                (folder/name).mkdir(parents=True)
            for name in ["etc/machine-id", "etc/passwd", "etc/group", "etc/shadow",
                         "etc/hostname", "var/lib/dpkg/status", "usr/bin/gnome-shell", "usr/bin/tar"]:
                (folder/name).write_text(name)

    def test_interrupted_and_promoted(self):
        resume.incomplete(self.target, self.base)
        (self.target/"vendor").mkdir()
        resume.incomplete(self.target, self.base)
        stage = self.target/resume.STAGE
        stage.mkdir()
        (stage/"new").touch()
        with patch.object(os, "sync"):
            resume.promote(self.target)
        self.assertTrue((self.target/"new").is_file())
        old = self.target/resume.BEFORE
        self.assertTrue((old/"etc/shadow").is_file())
        self.assertEqual(old.stat().st_mode & 0o777, 0o700)
        self.assertTrue((self.target/"lost+found").is_dir())
        with self.assertRaises(ValueError):
            resume.incomplete(self.target, self.base)

    def test_configured_or_ambiguous_disk(self):
        for marker in ("etc/fstab", "etc/l420-root-id", "usr/lib/l420", "home/user", "boot/vmlinuz",
                       "lost+found/recovered", resume.STAGE, resume.BEFORE, "other"):
            with self.subTest(marker=marker):
                p = self.target/marker
                p.touch()
                with self.assertRaises(ValueError):
                    resume.incomplete(self.target, self.base)
                p.unlink()
        p = self.target/"etc/passwd"
        p.write_text("new account")
        with self.assertRaises(ValueError):
            resume.incomplete(self.target, self.base)
        p.unlink()
        p.symlink_to(self.base/"etc/passwd")
        with self.assertRaises(ValueError):
            resume.incomplete(self.target, self.base)

    def test_wrong_mode_no_writes(self):
        for mode in ("", "l420.mode=full", "l420.mode=resume l420.mode=check"):
            with patch.object(Path, "read_text", return_value=mode), patch.object(resume, "verify") as v:
                with self.assertRaisesRegex(ValueError, "entry"):
                    resume.main()
                v.assert_not_called()

    def test_reject_without_ac_or_with_factory_geometry(self):
        with patch.object(inst, "identify", return_value="disk"), \
             patch.object(inst, "power", return_value=False) as ac, \
             patch.object(resume.u, "from_path", return_value="0105"), patch.object(inst, "run") as run:
            with self.assertRaisesRegex(ValueError, "AC"):
                resume.verify("disk")
            ac.return_value = True
            with self.assertRaisesRegex(ValueError, "three-partition"):
                resume.verify("disk")
            run.assert_not_called()

    def test_confirm_and_recheck(self):
        for answer in ("", "ERASE L420", "resume L420", "RESUME L420 ", "RESUME L420"):
            with contextlib.ExitStack() as s:
                s.enter_context(patch.object(Path, "read_text", return_value="l420.mode=resume"))
                s.enter_context(patch.object(os, "geteuid", return_value=0))
                s.enter_context(patch.object(os, "getppid", return_value=1))
                s.enter_context(patch.object(resume, "verify", side_effect=["old", "new"]))
                for name, value in dict(identify="disk", output="squashfs", account=("user", ""),
                                        preflight=None, power=True).items():
                    s.enter_context(patch.object(inst, name, return_value=value))
                s.enter_context(patch("builtins.input", return_value=answer))
                s.enter_context(contextlib.redirect_stdout(io.StringIO()))
                mount = s.enter_context(patch.object(inst,"mounted"))
                part = s.enter_context(patch.object(full, "repartition"))
                if answer == "RESUME L420":
                    with self.assertRaisesRegex(ValueError, "changed"):
                        resume.main()
                else:
                    resume.main()
                mount.assert_not_called()
                part.assert_not_called()

    def test_compatibility_tar_and_preflight_failure(self):
        with patch.object(inst, "run") as run:
            run.side_effect = subprocess.CalledProcessError(2, "tar")
            with self.assertRaises(subprocess.CalledProcessError):
                inst.preflight(True)
            self.assertEqual(run.call_args.args[:2], ("/usr/bin/busybox", "tar"))
        with patch.object(inst, "run"):
            with self.assertRaisesRegex(ValueError, "driver payload"):
                inst.preflight(True)
