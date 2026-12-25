# SPDX-License-Identifier: GPL-2.0-only
import hashlib
from importlib.machinery import SourceFileLoader
import importlib.util
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]


def load(name):
    loader = SourceFileLoader(name, str(ROOT / "tools" / name))
    spec = importlib.util.spec_from_loader(name, loader)
    module = importlib.util.module_from_spec(spec)
    loader.exec_module(module)
    return module


kit = load("l420-drivers")
matrix = load("build-matrix")


class Kit(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.source = self.root / "vendor"
        self.source.mkdir()
        self.data = {"test%d" % i: bytes([i]) for i in range(6)}
        manifest = self.root / "manifest"
        manifest.write_text("".join("%s  %s\n" % (hashlib.sha256(v).hexdigest(), k)
                                    for k, v in self.data.items()))
        for k, v in self.data.items():
            (self.source / k).write_bytes(v)
        (self.source / "unlisted").write_text("not a firmware input")
        replaced = patch.object(kit, "MANIFEST", manifest)
        replaced.start()
        self.addCleanup(replaced.stop)

    def test_allowlist_only(self):
        self.assertEqual(kit.firmware(self.source), self.data)

    def test_changed_file(self):
        (self.source / "test0").write_text("changed")
        with self.assertRaises(ValueError):
            kit.firmware(self.source)

    def test_symlink(self):
        (self.source / "test1").unlink()
        (self.source / "test1").symlink_to("test2")
        with self.assertRaises(OSError):
            kit.firmware(self.source)

    def test_unknown_deb_not_executed(self):
        with patch.object(subprocess, "run") as run:
            with self.assertRaises(ValueError):
                kit.firmware(self.source / "test0")
            run.assert_not_called()

    def test_never_overwrite(self):
        with self.assertRaises(ValueError):
            kit.prepare(self.source, self.source)
        self.assertTrue((self.source / "unlisted").exists())

    def test_incomplete_kit_cleanup(self):
        dest = self.root / "new"
        with patch.object(kit, "verify"), patch.object(kit, "PAYLOAD", self.root / "empty"):
            with self.assertRaises(OSError):
                kit.prepare(self.source, dest)
        self.assertFalse(dest.exists())

    def test_generic_tables(self):
        rows = [r.split() for r in (matrix.WIFI / "matrix.tsv").read_text().splitlines()]
        text = (matrix.WIFI / "coefficients.txt").read_text()
        self.assertEqual(len(matrix.pack(text, rows)), 39632)
        with self.assertRaises(ValueError):
            matrix.pack(text.replace("-1703", "-1704", 1), rows)
