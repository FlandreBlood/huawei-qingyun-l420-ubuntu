# SPDX-License-Identifier: GPL-2.0-only
import struct
import tempfile
import unittest
import zlib
from pathlib import Path
from tools import ufs_profile as u


def fixture(layout=u.DIRECT, salt=1):
    # Synthetic records only. Deliberately not a mountable filesystem.
    blocks = {}
    array = bytearray(16384)
    for i, (start, count) in enumerate(layout):
        off = i*128
        array[off:off+16] = u.LINUX if i else u.ESP
        array[off+16:off+32] = bytes([i+salt])*16
        struct.pack_into("<QQ", array, off+32, start, start+count-1)
    for lba, alternate, loc in [(1, u.BLOCKS-1, 2), (u.BLOCKS-1, 1, u.BLOCKS-5)]:
        h = bytearray(4096)
        struct.pack_into("<8sIIIIQQQQ16sQIII", h, 0, b"EFI PART", 65536, 92,
                         0, 0, lba, alternate, 6, u.BLOCKS-6, bytes([salt])*16,
                         loc, 128, 128, zlib.crc32(array))
        struct.pack_into("<I", h, 16, zlib.crc32(h[:92]))
        blocks[lba] = h
        blocks[loc] = array.copy()
    root = bytearray(4096)
    struct.pack_into("<I", root, 1028, u.COUNT)
    struct.pack_into("<I", root, 1048, 2)
    root[1080:1082] = b"\x53\xef"
    root[1128:1144] = bytes([salt+9])*16
    blocks[u.ROOT] = root
    return blocks


def check(data, sector=4096, count=u.BLOCKS):
    return u.inspect(lambda lba, n: data[lba], sector, count*sector)


class ProfileTests(unittest.TestCase):
    def test_original_layout_never_emits(self):
        self.assertIsNone(check(fixture(u.FACTORY)))

    def test_runtime_profiles(self):
        profiles = set()
        for layout in (u.FACTORY, u.DIRECT):
            for salt in (13, 93):
                data = fixture(layout, salt)
                start, count = layout[-1]
                data[start] = data[u.ROOT].copy()
                struct.pack_into("<I", data[start], 1028, count)
                result = u.inspect(lambda a, n: data[a], 4096, u.BLOCKS*4096, runtime=True)
                self.assertEqual(len(result), 92)
                self.assertEqual(bytes.fromhex(result)[:2], bytes([1, len(layout)]))
                profiles.add(result)
                data[start][1028] ^= 1
                with self.assertRaises(ValueError):
                    u.inspect(lambda a, n: data[a], 4096, u.BLOCKS*4096, runtime=True)
        self.assertEqual(len(profiles), 4)

    def test_distinct_profiles(self):
        a = u.render(check(fixture()))
        self.assertIn("L420_ROOT_UUID", a)
        self.assertNotEqual(a, u.render(check(fixture(salt=20))))

    def test_wrong_geometry(self):
        for bs, blocks in [(512, u.BLOCKS*8), (4096, u.BLOCKS+1)]:
            with self.assertRaises(ValueError):
                check(fixture(), bs, blocks)

    def test_checksums(self):
        for lba in (1, 2, u.BLOCKS-1, u.BLOCKS-5):
            data = fixture()
            data[lba][35] ^= 1
            with self.assertRaises(ValueError):
                check(data)

    def test_individually_valid_but_inconsistent(self):
        data = fixture()
        other = fixture(salt=2)
        for lba in (u.BLOCKS-1, u.BLOCKS-5):
            data[lba] = other[lba]
        with self.assertRaises(ValueError):
            check(data)

    def test_ext4(self):
        for offset in (1028, 1048, 1080, 1360):
            data = fixture()
            data[u.ROOT][offset] ^= 1
            with self.assertRaises(ValueError):
                check(data)

    def test_wrong_partition_offset(self):
        with self.assertRaises(ValueError):
            check(fixture(u.BOOT_PAIR + [(u.ROOT+1, u.COUNT-1)]))

    def test_small_file_unchanged(self):
        with tempfile.TemporaryDirectory() as d:
            path = Path(d) / "file"
            path.write_bytes(b"test")
            with self.assertRaises(ValueError):
                u.from_path(path)
            self.assertEqual(path.read_bytes(), b"test")
