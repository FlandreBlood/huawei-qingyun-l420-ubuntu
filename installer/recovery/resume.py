#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Finish a verified v0.3.1 full install interrupted at the driver tar step."""
import os
from pathlib import Path
import stat
import subprocess
import sys
import uuid

# The two patched modules live in the initramfs. Only the signed-off USB
# manifest supplies probe.py and ufs_profile.py.
sys.path.insert(0, str(Path(__file__).resolve().parent))
import install as ctx
sys.path.insert(0, str(Path(__file__).resolve().parent))
import full
import ufs_profile as u
from ufs_profile import require

RO = "ro,noload,nodev,nosuid,noexec"
BASE = set("bin boot dev etc home lib media mnt opt proc root run sbin snap srv sys tmp usr var lost+found".split())
BEFORE = ".l420-before-resume"
STAGE = ".l420-new-system"


def incomplete(folder, source=Path("/")):
    entries = {p.name for p in folder.iterdir()}
    require(BASE <= entries <= BASE | {"vendor"}, "unexpected root contents or previous repair")
    for name in ("etc", "home", "usr", "usr/lib", "usr/bin", "boot", "var", "var/lib",
                 "var/lib/dpkg", "lost+found"):
        require(stat.S_ISDIR((folder/name).lstat().st_mode), "unexpected folder " + name)
    for name in ("boot", "home", "lost+found"):
        require(not any((folder/name).iterdir()), "nonempty " + name)
    for name in ("etc/fstab", "etc/l420-root-id", "usr/lib/l420", "usr/sbin/policy-rc.d",
                 "run/l420-new-root"):
        require(not os.path.lexists(folder/name), "configured system or later installation stage")
    for name in ("etc/machine-id", "etc/passwd", "etc/group", "etc/shadow", "etc/hostname",
                 "var/lib/dpkg/status", "usr/bin/gnome-shell", "usr/bin/tar"):
        a, b = folder/name, source/name
        require(stat.S_ISREG(a.lstat().st_mode) and a.stat().st_size == b.stat().st_size
                and ctx.digest(a) == ctx.digest(b), "not the unconfigured USB base: " + name)


def verify(dev):
    require(ctx.identify() == dev and ctx.power(), "device changed or AC disconnected")
    profile = u.from_path(dev, runtime=True)
    require(profile.startswith("0103") and full.partitions_ready(dev), "need exact three-partition UFS")
    mounts = {s.split()[2] for s in Path("/proc/self/mountinfo").read_text().splitlines()}
    require(str(dev) not in Path("/proc/swaps").read_text(), "swap active")
    for n in range(1, 4):
        part = Path(str(dev)+str(n))
        sysdir = Path("/sys/class/block")/part.name
        require((sysdir/"dev").read_text().strip() not in mounts, "partition in use")
        if n > 1:
            require(ctx.blk(part, "TYPE") == "ext4", "expected ext4")
            with part.open("rb") as f:
                f.seek(1024)
                sb = f.read(1024)
            require(int.from_bytes(sb[58:60], "little") == 1 and not sb[96] & 4, "unclean filesystem")
            ctx.run("e2fsck", "-n", part, stdout=subprocess.DEVNULL)
    boot, root = str(dev)+"2", str(dev)+"3"
    bootid, rootid = ctx.blk(boot, "UUID"), ctx.blk(root, "UUID")
    require(profile.endswith(uuid.UUID(rootid).hex) and ctx.blk(root, "LABEL") == "L420Ubuntu",
            "not the expected Ubuntu volume")
    with dev.open("rb") as disk:
        blocks = {}
        for pos, count in ((1, 1), (2, 4), (u.BLOCKS-5, 4), (u.BLOCKS-1, 1)):
            disk.seek(pos*u.BLOCK)
            blocks[pos] = disk.read(count*u.BLOCK)
    require(blocks[2][312:384] == "Ubuntu".encode("utf-16-le").ljust(72, b"\0"),
            "unexpected third partition name")
    with ctx.mounted(boot, ctx.BOOT, RO):
        ctx.free_paths(full=True)
        require(b"l420.volume=" not in (ctx.BOOT/"grub/grub.cfg").read_bytes(),
                "Ubuntu menu already present")
    with ctx.mounted(root, ctx.DEST, RO):
        incomplete(ctx.DEST)
        require(ctx.room(ctx.DEST) >= 20 << 30, "need 20 GiB free")
    return profile, bootid, rootid, blocks


def promote(folder):
    staging = folder / STAGE
    old = folder / BEFORE
    old.mkdir(mode=0o700)
    for item in list(folder.iterdir()):
        if item.name not in (BEFORE, STAGE, "lost+found"):
            item.rename(old / item.name)
    for item in list(staging.iterdir()):
        item.rename(folder / item.name)
    staging.rmdir()
    folder.chmod(0o755)
    os.sync()


def main():
    modes = [s for s in Path("/proc/cmdline").read_text().split() if s.startswith("l420.mode=")]
    require(modes == ["l420.mode=resume"] and os.geteuid() == 0 and os.getppid() == 1 and
            ctx.output("findmnt", "-no", "FSTYPE", "--target", "/") == "squashfs",
            "boot the recovery entry")
    print("L420 RESUME - interrupted v0.3.1 full installation only")
    dev = ctx.identify()
    state = verify(dev)
    ctx.preflight(True)
    print("PASS interrupted install. No writes yet. No format or repartition.")
    print("A new system will be staged on partition 3. Previous files kept in /" + BEFORE)
    print("Replaces the boot menu on partition 2. Keep AC and USB connected.")
    user, password = ctx.account()
    if input("Type RESUME L420 to finish the installation: ") != "RESUME L420":
        print("Cancelled. No changes.")
        return
    require(verify(dev) == state and ctx.power(), "disk or AC changed")
    profile, bootid, rootid, blocks = state
    with ctx.mounted(str(dev)+"3", ctx.DEST, "rw,noatime"):
        incomplete(ctx.DEST)
        stage = ctx.DEST / STAGE
        stage.mkdir(mode=0o755)
        ctx.populate(user, password, direct=True, rootid=rootid, dest=stage)
        require(ctx.power() and (stage/"etc/l420-root-id").read_text().strip() == "L420-ROOT-"+rootid,
                "staged root or AC mismatch")
        promote(ctx.DEST)
    full.finish(ctx, dev, profile, bootid, rootid, blocks)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError, EOFError, KeyboardInterrupt) as exc:
        print("STOP:", exc)
        sys.exit(1)
