#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Offline L420 UFS checker. No writes to devices or input images."""
import argparse
import fcntl
import os
import stat
import struct
import sys
import uuid
import zlib
from pathlib import Path

BLOCK = 4096
BLOCKS = 124692480
ROOT = 393472
COUNT = 124298752
ESP = uuid.UUID("c12a7328-f81f-11d2-ba4b-00a0c93ec93b").bytes_le
LINUX = uuid.UUID("0fc63daf-8483-4772-8e79-3d69d8477de4").bytes_le
BOOT_PAIR = [(256, 131072), (131328, 262144)]
FACTORY = BOOT_PAIR + [(ROOT, 31077120), (31470592, 13854720), (45325312, 79366912)]
DIRECT = BOOT_PAIR + [(ROOT, COUNT)]


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def header(read, lba, alternate, table):
    data = bytearray(read(lba, 1))
    require(len(data) == BLOCK and data[:8] == b"EFI PART", "invalid GPT signature")
    rev, length, crc, reserved = struct.unpack_from("<4I", data, 8)
    require((rev, length, reserved) == (65536, 92, 0), "unexpected GPT header")
    struct.pack_into("<I", data, 16, 0)
    require(zlib.crc32(data[:length]) == crc, "GPT header checksum")
    require(struct.unpack_from("<4Q", data, 24) == (lba, alternate, 6, BLOCKS-6),
            "wrong GPT bounds")
    position, entries, size, check = struct.unpack_from("<Q3I", data, 72)
    require((position, entries, size) == (table, 128, 128), "partition table layout")
    raw = bytes(read(table, 4))
    require(len(raw) == 16384 and zlib.crc32(raw) == check, "partition checksum")
    require(any(data[56:72]), "missing disk ID")
    return crc, data[56:72], check, raw


def inspect(read, block_size, capacity, runtime=False):
    require((block_size, capacity) == (BLOCK, BLOCKS*BLOCK), "unsupported disk geometry")
    pc, disk, ac, a = header(read, 1, BLOCKS-1, 2)
    bc, other, _, b = header(read, BLOCKS-1, 1, BLOCKS-5)
    require(disk == other and a == b, "primary and backup GPT disagree")
    rows, ids = [], set()
    for i in range(128):
        entry = a[i*128:(i+1)*128]
        if not any(entry):
            continue
        require(i == len(rows) and i < 5, "unexpected partition slot")
        require(entry[:16] == (ESP if i == 0 else LINUX), "unexpected partition type")
        require(any(entry[16:32]) and entry[16:32] not in ids, "invalid partition ID")
        ids.add(entry[16:32])
        first, last, attr = struct.unpack_from("<3Q", entry, 32)
        require(attr == 0, "partition attributes need review")
        rows.append((first, last+1-first))
    if rows == FACTORY and not runtime:
        return None
    require(rows in (DIRECT, FACTORY), "unsupported partition boundaries")
    start, count = rows[-1]
    sb = read(start, 1)[1024:2048]
    require(len(sb) == 1024 and sb[56:58] == b"\x53\xef", "missing ext4 superblock")
    require(struct.unpack_from("<I", sb, 24)[0] == 2, "expected 4096-byte filesystem blocks")
    require(struct.unpack_from("<I", sb, 4)[0] == count and not any(sb[336:340]),
            "filesystem must fill the final partition")
    require(any(sb[104:120]), "missing filesystem UUID")
    if runtime:
        return struct.pack("<BBIII16s16s", 1, len(rows), pc, bc, ac, disk, sb[104:120]).hex()
    return (pc, bc, ac, sb[104:120])


def from_path(path, runtime=False):
    fd = os.open(path, os.O_RDONLY | os.O_CLOEXEC | os.O_NONBLOCK)
    try:
        info = os.fstat(fd)
        if stat.S_ISBLK(info.st_mode):
            sector, size = bytearray(4), bytearray(8)
            fcntl.ioctl(fd, 0x1268, sector)  # BLKSSZGET
            fcntl.ioctl(fd, 0x80081272, size)  # BLKGETSIZE64 on arm64 / x86_64
            block_size, capacity = int.from_bytes(sector, sys.byteorder), int.from_bytes(size, sys.byteorder)
        else:
            require(stat.S_ISREG(info.st_mode), "need a whole disk or raw disk file")
            block_size, capacity = BLOCK, info.st_size
        return inspect(lambda start, n: os.pread(fd, n*BLOCK, start*BLOCK), block_size, capacity, runtime)
    finally:
        os.close(fd)


def render(result):
    pc, bc, ac, ident = result
    return (f"#define P_CRC 0x{pc:08x}U\n#define B_CRC 0x{bc:08x}U\n"
            f"#define A_CRC 0x{ac:08x}U\n#define L420_ROOT_UUID "
            "{" + ",".join(hex(v) for v in ident) + "}\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("disk", help="whole 4 KiB-sector device or sparse raw disk file")
    parser.add_argument("--emit", action="store_true", help="legacy v0.1.1 only: create private/newids.h for a direct root")
    args = parser.parse_args()
    try:
        result = from_path(args.disk)
        if result is None:
            require(not args.emit, "factory layout cannot be used as a direct root")
            print("FACTORY-LIKE: five partitions. No install or profile generated.")
            return 0
        print("DIRECT: both GPT copies, root boundaries and ext4 geometry match.")
        if args.emit:
            folder = Path(__file__).resolve().parents[1] / "private"
            folder.mkdir(mode=0o700, exist_ok=True)
            st = folder.lstat()
            require(stat.S_ISDIR(st.st_mode) and st.st_uid == os.geteuid() and not st.st_mode & 0o077,
                    "private directory must be owned by you with mode 0700")
            fd = os.open(folder / "newids.h", os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600)
            with os.fdopen(fd, "w") as out:
                out.write(render(result))
            print("Created private/newids.h. Keep the header and modules local.")
        return 0
    except (ValueError, OSError) as exc:
        print("STOP:", exc.strerror if isinstance(exc, OSError) else exc, file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
