# SPDX-License-Identifier: GPL-2.0-only
"""Only called after the interactive installer confirms factory -> direct."""
import fcntl
import os
from pathlib import Path
import stat
import struct
import time
import uuid
import zlib

import ufs_profile as u
from ufs_profile import require


def plan(read, token):
    require(token.startswith("0105") and
            u.inspect(read, u.BLOCK, u.BLOCKS*u.BLOCK, True) == token, "factory disk changed")
    first, last = 1, u.BLOCKS-1
    old = {pos: bytes(read(pos, n)) for pos, n in
           [(last-4, 4), (last, 1), (2, 4), (first, 1)]}
    table = bytearray(16384)
    table[:256] = old[2][:256]  # preserve the board's ESP and boot partition
    struct.pack_into("<16s16sQQQ", table, 256, u.LINUX, uuid.uuid4().bytes_le,
                     u.ROOT, u.ROOT+u.COUNT-1, 0)
    name = "Ubuntu".encode("utf-16-le")
    table[312:312+len(name)] = name
    new = {}
    for pos, entries in [(last, last-4), (first, 2)]:
        h = bytearray(old[pos])
        struct.pack_into("<I", h, 88, zlib.crc32(table))
        struct.pack_into("<I", h, 16, 0)
        struct.pack_into("<I", h, 16, zlib.crc32(h[:92]))
        new[entries] = bytes(table)
        new[pos] = bytes(h)
        u.header(lambda lba, n: new[lba], pos, last if pos == first else first, entries)
    return old, new


def update(fd, blocks):
    for pos, data in blocks.items():
        require(os.pwrite(fd, data, pos*u.BLOCK) == len(data), "short GPT write")
        os.fsync(fd)
        require(os.pread(fd, len(data), pos*u.BLOCK) == data, "GPT read-back")


def repartition(dev, token, power):
    fd = os.open(dev, os.O_RDWR | os.O_CLOEXEC | os.O_EXCL | os.O_NOFOLLOW)
    try:
        device = os.fstat(fd)
        require(stat.S_ISBLK(device.st_mode) and device.st_rdev == dev.stat().st_rdev,
                "not the selected disk")
        read = lambda start, n: os.pread(fd, n*u.BLOCK, start*u.BLOCK)
        old, new = plan(read, token)
        require(power(), "AC disconnected")
        try:
            update(fd, new)
            fcntl.ioctl(fd, 0x125f)  # BLKRRPART, with all partitions closed
            for _ in range(60):
                if partitions_ready(dev):
                    break
                time.sleep(.1)
            require(partitions_ready(dev) and power(), "new partitions not ready or AC lost")
            for pos, data in new.items():
                require(read(pos, len(data)//u.BLOCK) == data, "table changed")
        except BaseException:
            # Safe only before mkfs. Never restore the old GPT over formatted data.
            update(fd, old)
            fcntl.ioctl(fd, 0x125f)
            raise
    finally:
        os.close(fd)
    return new


def partitions_ready(dev):
    parent = Path("/sys/block") / dev.name
    for n, (start, count) in enumerate(u.DIRECT, 1):
        part = parent / (dev.name + str(n))
        node = Path(str(dev) + str(n))
        if not node.is_block_device() or not part.is_dir():
            return False
        info = node.stat()
        if ((part/"dev").read_text().strip() != f"{os.major(info.st_rdev)}:{os.minor(info.st_rdev)}"
                or int((part/"start").read_text()) != start*8
                or int((part/"size").read_text()) != count*8 or any((part/"holders").iterdir())):
            return False
    return all(not (parent / (dev.name + str(n))).exists() for n in (4, 5))


def install(ctx, dev, token, user, password):
    require(ctx.identify() == dev and ctx.inspect(dev) == token and ctx.power(), "device or AC changed")
    boot, root = str(dev)+"2", str(dev)+"3"
    boot_id = ctx.blk(boot, "UUID")
    print("Replacing OS, recovery and DATA. Do not interrupt.")
    expected = repartition(dev, token, ctx.power)
    require(ctx.identify() == dev and partitions_ready(dev) and ctx.power(), "device changed")
    # Without -F, mke2fs can prompt on the original ext4 signature.
    ctx.run("mkfs.ext4", "-q", "-F", "-b", "4096", "-i", "65536", "-m", "1",
            "-E", "nodiscard", "-L", "L420Ubuntu", root)
    profile = u.from_path(dev, runtime=True)
    rootid = ctx.blk(root, "UUID")
    require(profile.startswith("0103") and profile.endswith(uuid.UUID(rootid).hex), "root geometry")
    with ctx.mounted(root, ctx.DEST, "rw,noatime"):
        ctx.populate(user, password, direct=True, rootid=rootid)
    finish(ctx, dev, profile, boot_id, rootid, expected)


def finish(ctx, dev, profile, boot_id, rootid, expected):
    boot, root = str(dev)+"2", str(dev)+"3"
    ctx.run("e2fsck", "-fn", root)
    with dev.open("rb") as disk:
        for pos, data in expected.items():
            disk.seek(pos*u.BLOCK)
            require(disk.read(len(data)) == data, "unexpected partition change")
    require(ctx.power() and ctx.blk(boot, "UUID") == boot_id and
            u.from_path(dev, runtime=True) == profile, "AC or identity changed")
    opts = "rw,noatime,nodev,nosuid,noexec"
    cfg = ctx.BOOT/"grub/grub.cfg"
    draft = ctx.BOOTDIR/"menu"
    text = ctx.menu(boot_id, profile, rootid, direct=True)
    with ctx.mounted(boot, ctx.BOOT, opts):
        ctx.free_paths(full=True)
        ctx.BOOTDIR.mkdir(mode=0o700)
        for name in ("Image", "initrd.gz"):
            ctx.shutil.copyfile(ctx.MEDIA/name, ctx.BOOTDIR/name)
        draft.write_text(text)
        draft.chmod(0o600)
        os.sync()
    with ctx.mounted(boot, ctx.BOOT, opts):
        for name in ("Image", "initrd.gz"):
            require(ctx.digest(ctx.MEDIA/name) == ctx.digest(ctx.BOOTDIR/name), "boot verification")
        require(draft.read_text() == text, "GRUB draft mismatch")
        os.replace(draft, cfg)
        os.sync()
    with ctx.mounted(boot, ctx.BOOT, "ro,noload,nodev,nosuid,noexec"):
        require(cfg.read_text() == text, "GRUB read-back")
    print("INSTALL COMPLETE. Direct Ubuntu root. Power off before removing USB.")
