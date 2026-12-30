# SPDX-License-Identifier: GPL-2.0-only
import contextlib
import io
import os
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

from test_installer import ROOT, inst
from test_ufs import fixture, u

with patch.object(sys, "path", [str(ROOT/"tools"), str(ROOT/"installer"), *sys.path]):
    import full


def synthetic():
    data = fixture(u.FACTORY)
    # Complete the fake DATA superblock without needing a real disk.
    first, blocks = u.FACTORY[-1]
    data[first] = sb = data.pop(u.ROOT)
    sb[1028:1032] = blocks.to_bytes(4, "little")
    return data


def profile(mapping):
    return u.inspect(lambda n, k: mapping[n], u.BLOCK, u.BLOCK*u.BLOCKS, True)


class DirectGuards(unittest.TestCase):
    def test_plan(self):
        a = synthetic()
        token = profile(a)
        read = lambda pos, size: a[pos]
        original, new = full.plan(read, token)
        self.assertEqual(list(new), [u.BLOCKS-5, u.BLOCKS-1, 2, 1])
        self.assertEqual(new[2][:256], original[2][:256])
        self.assertFalse(any(new[2][384:]))
        self.assertNotEqual(new[2][272:288], original[2][272:288])
        self.assertNotEqual(new[2], full.plan(read, token)[1][2])
        for pos in (1, u.BLOCKS-1):
            self.assertEqual(new[pos][56:72], original[pos][56:72])
        new[u.ROOT] = fixture()[u.ROOT]
        direct = profile(new)
        self.assertEqual(direct[:4], "0103")
        with self.assertRaises(ValueError):
            full.plan(lambda n, k: new[n], direct)
        with self.assertRaises(ValueError):
            full.plan(read, token[:-2]+"ff")
        a[u.BLOCKS-5][1] ^= 1
        with self.assertRaises(ValueError):
            full.plan(read, token)

    def test_update_and_restore_on_sparse_file(self):
        a = synthetic()
        original, new = full.plan(lambda n, k: a[n], profile(a))
        with tempfile.TemporaryFile() as temp:
            fd = temp.fileno()
            temp.truncate(u.BLOCKS*u.BLOCK)
            os.pwrite(fd, b"keep", 0)
            os.pwrite(fd, b"keep", u.ROOT*u.BLOCK)
            full.update(fd, original)
            full.update(fd, new)
            full.update(fd, original)
            for lba, b in original.items():
                self.assertEqual(os.pread(fd, len(b), lba*u.BLOCK), b)
            for lba in (0, u.ROOT):
                self.assertEqual(os.pread(fd, 4, lba*u.BLOCK), b"keep")
            with patch.object(os, "pwrite", return_value=1), self.assertRaises(ValueError):
                full.update(fd, new)
            with patch.object(os, "pread", return_value=b""), self.assertRaises(ValueError):
                full.update(fd, new)

    def test_menu(self):
        rootid = "12345678-1234-1234-1234-123456789abc"
        token = "0103" + "dd"*28 + rootid.replace("-", "")
        menu = inst.menu(rootid, token, rootid, direct=True)
        self.assertEqual(menu.count("l420.volume="+token), 2)
        self.assertIn("l420.basic=1", menu)
        self.assertNotIn("relay", menu)
        with self.assertRaises(ValueError):
            inst.menu(rootid, token, "0"+rootid[1:], direct=True)

    def test_no_full_without_confirmation(self):
        for mode, answer in [("check", None), ("full l420.mode=install", None),
                             ("full", "INSTALL L420"), ("full", ""), ("full", "ERASE L420 ")]:
            with contextlib.ExitStack() as s:
                s.enter_context(patch.dict(sys.modules, {"full": full}))
                for name, value in dict(identify=Path("/dev/fake"), inspect="0105"+"dd"*44,
                                        free_paths=None, power=True, preflight=None, prompt_secret="fake",
                                        output="squashfs").items():
                    s.enter_context(patch.object(inst,name,return_value=value))
                s.enter_context(patch.object(inst.os, "geteuid", return_value=0))
                s.enter_context(patch.object(inst.os, "getppid", return_value=1))
                s.enter_context(patch.object(inst, "mounted", side_effect=lambda *a: contextlib.nullcontext()))
                s.enter_context(patch.object(inst.u, "from_path", return_value="0103"+"aa"*44))
                s.enter_context(patch.object(Path, "read_text", return_value="l420.mode="+mode))
                s.enter_context(patch.object(Path, "is_file", return_value=True))
                prompt = s.enter_context(patch("builtins.input", side_effect=("vmuser", answer)))
                write = s.enter_context(patch.object(full, "install"))
                loop = s.enter_context(patch.object(inst, "install"))
                s.enter_context(contextlib.redirect_stdout(io.StringIO()))
                inst.main()
                write.assert_not_called()
                loop.assert_not_called()
                self.assertEqual(prompt.call_count, 0 if answer is None else 2)

    def test_unverified_disk_or_ac(self):
        with patch.object(inst, "identify", return_value="x"), \
             patch.object(inst, "inspect", return_value="y"), \
             patch.object(inst, "power", return_value=False), \
             patch.object(full, "repartition") as change:
            for dev, token in [("x","z"),("device","y"),("x","y")]:
                with self.assertRaises(ValueError):
                    full.install(inst, dev, token, "vmtest", "")
            change.assert_not_called()
