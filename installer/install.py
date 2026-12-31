#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Offline installation. Runs from a verified, read-only USB in early boot."""
import contextlib
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
import termios
import uuid

MEDIA = Path("/run/media")
sys.path.insert(0, str(MEDIA))
import probe
import ufs_profile as u
from ufs_profile import require

BOOT = Path("/run/boot")
DATA = Path("/run/data")
DEST = Path("/run/target")
BOOTDIR = BOOT / "l420-ubuntu26"
MENU = BOOT / "grub/custom.cfg"
FOLDER = DATA / ".l420-ubuntu26"
IMAGE = FOLDER / "root.ext4"
SIZE = 32 << 30
FLAGS = ("rdinit=/init console=tty0 initcall_blacklist=sysfb_init,efi_rtc_driver_init "
         "loglevel=4 efi_pstore.pstore_disable=1 pstore.backend=ramoops maxcpus=8 "
         "cpuidle.off=1 clk_ignore_unused pd_ignore_unused l420.wdclk=1 l420.wdearly=1 "
         "usbcore.autosuspend=-1 net.ifnames=0 systemd.gpt_auto=0 iommu.strict=1 "
         "iommu.passthrough=0")


def run(*args, **kw):
    return subprocess.run(args, check=True, **kw)


def output(*args):
    return run(*args, stdout=subprocess.PIPE, text=True).stdout.strip()


def identify():
    require(all(probe.check().values()), "board or SoC mismatch")
    disks = []
    for disk in Path("/sys/block").glob("sd*"):
        path = (disk / "device").resolve()
        if ("f8300000.ufs" in path.parts and re.fullmatch(r"\d+:\d+:\d+:3", path.name)
                and not any(p.startswith("usb") for p in path.parts)
                and (disk / "removable").read_text().strip() == "0"):
            disks.append(Path("/dev") / disk.name)
    require(len(disks) == 1, "expected one internal UFS LUN3")
    return disks[0]


def power():
    return any(probe.read(p / "type").strip() in (b"Mains", b"USB", b"USB_C", b"USB_PD")
               and probe.read(p / "online").strip() == b"1"
               for p in Path("/sys/class/power_supply").iterdir())


def blk(dev, key):
    return output("blkid", "-p", "-s", key, "-o", "value", dev)


def inspect(dev):
    token = u.from_path(dev, runtime=True)
    require(token.startswith("0105"), "only the original five-partition layout is accepted")
    mounts = {s.split()[2] for s in Path("/proc/self/mountinfo").read_text().splitlines()}
    for n, (start, blocks) in enumerate(u.FACTORY, 1):
        node = Path(str(dev) + str(n))
        sysdir = Path("/sys/class/block") / node.name
        require(node.is_block_device() and (sysdir / "dev").read_text().strip() not in mounts
                and not any((sysdir / "holders").iterdir())
                and int((sysdir / "start").read_text()) == start * 8
                and int((sysdir / "size").read_text()) == blocks * 8, "partition busy or changed")
        if n in (2, 5):
            require(blk(node, "TYPE") == "ext4", "expected ext4 for /boot and DATA")
            with node.open("rb") as f:
                f.seek(1024)
                sb = f.read(1024)
            require(int.from_bytes(sb[58:60], "little") == 1 and not sb[96] & 4,
                    "unclean ext4, shut down the factory OS normally first")
            run("e2fsck", "-n", node, stdout=subprocess.DEVNULL)
    require(str(dev) not in Path("/proc/swaps").read_text(), "swap in use")
    return token


@contextlib.contextmanager
def mounted(src, dest, options, bind=False):
    dest.mkdir(parents=True, exist_ok=True)
    if bind:
        run("mount", "--bind", src, dest)
    else:
        run("mount", "-t", "ext4", "-o", options, src, dest)
    try:
        yield
    finally:
        run("umount", dest)


def room(path):
    st = os.statvfs(path)
    return st.f_bavail * st.f_frsize


def free_paths(full=False):
    grub = BOOT / "grub"
    cfg = grub / "grub.cfg"
    require(grub.is_dir() and not grub.is_symlink() and cfg.is_file() and not cfg.is_symlink()
            and cfg.stat().st_size < 2**20 and (full or b"custom.cfg" in cfg.read_bytes()),
            "factory GRUB has no supported custom.cfg hook")
    for p in (MENU, BOOTDIR) if full else (MENU, BOOTDIR, FOLDER):
        require(not os.path.lexists(p), f"{p.name} exists, refusing to overwrite")
    require(room(BOOT) >= 128 << 20 and (full or room(DATA) >= SIZE + (4 << 30)),
            "need 128 MiB on boot (alongside also needs 36 GiB on DATA)")


def prompt_secret():
    fd = sys.stdin.fileno()
    saved = termios.tcgetattr(fd)
    attrs = termios.tcgetattr(fd)
    attrs[3] &= ~(termios.ECHO | termios.ECHONL)
    termios.tcsetattr(fd, termios.TCSAFLUSH, attrs)
    try:
        value = input("New password (hidden, US keyboard): ")
        require(10 <= len(value) <= 128 and value.isascii() and value.isprintable()
                and ":" not in value and input("\nRepeat password: ") == value,
                "password mismatch, colon or length outside 10..128")
        return value
    finally:
        termios.tcsetattr(fd, termios.TCSAFLUSH, saved)
        print()


def menu(boot_id, token, rootid, direct=False):
    if direct:
        require(re.fullmatch("0103[0-9a-f]{88}", token) and
                token.endswith(uuid.UUID(rootid).hex), "bad direct profile")
        entries = "set default=0\nset timeout_style=menu\nset timeout=8\n"
        for label, extra in (("desktop", "lab.stage22=1 lab.internal22=1 lab.desktop=1 "
                              "l420.rc0=1 l420.rc1=1 lab.edp=1 lab.bl=1 lab.ec=1 lab.g78=1"),
                             ("basic graphics, no extras", "l420.basic=1 lab.nofp=1 l420.noauto=1")):
            entries += f"""menuentry 'Ubuntu 26.04 LTS - L420 {label}' {{
    search --no-floppy --fs-uuid --set=root {uuid.UUID(boot_id)}
    linux /l420-ubuntu26/Image {FLAGS} l420.volume={token} l420.rootid={uuid.UUID(rootid).hex} {extra}
    initrd /l420-ubuntu26/initrd.gz
}}
"""
        return entries
    require(re.fullmatch("0105[0-9a-f]{88}", token), "bad profile")
    return f"""if [ -f $prefix/../l420-ubuntu26/Image -a -f $prefix/../l420-ubuntu26/initrd.gz ]; then
  set timeout_style=menu
  set timeout=12
  set default=l420-ubuntu26
  menuentry 'Ubuntu 26.04 LTS - L420 (32 GiB)' --id l420-ubuntu26 {{
    search --no-floppy --fs-uuid --set=root {uuid.UUID(boot_id)}
    linux /l420-ubuntu26/Image {FLAGS} l420.volume={token} l420.rootid={uuid.UUID(rootid).hex}
    initrd /l420-ubuntu26/initrd.gz
  }}
fi
"""


def coldplug_policy(dest):
    # Both installation modes and interrupted full installs use the same rc21 kernel.
    rules = dest / "etc/modprobe.d"
    require(not (dest / "etc").is_symlink() and not rules.is_symlink(),
            "unexpected modprobe configuration path")
    rules.mkdir(mode=0o755, parents=True, exist_ok=True)
    path = rules / "l420-coresight.conf"
    data = ('# L420 (Kirin 9006C), rc21. Legacy /amba/replicator@0 can Oops in\n'
            '# replicator_runtime_suspend during coldplug. Do not autoload this trace link.\n'
            'blacklist coresight_replicator\n')
    with path.open("x", encoding="ascii") as f:
        f.write(data)
    path.chmod(0o644)
    require(path.read_text(encoding="ascii") == data, "CoreSight policy verification")


def unpack(dest, direct):
    # The vendor 5.4 installer kernel lacks openat2. Use the static applet
    # already bundled in the verified base, only on these verified archives.
    for name in (("drivers.tar", "extras.tar") if direct else ("drivers.tar",)):
        run("/usr/bin/busybox", "tar", "--numeric-owner", "-xf", MEDIA / name, "-C", dest)
    require((dest / "usr/lib/modules/6.18.68-l420-rc21/modules.dep").is_file()
            and (dest / "vendor/firmware/hi1105/pilot/wifi_cfg").is_file(),
            "missing driver payload")
    if direct:
        require((dest / "usr/lib/l420/setup").is_file(), "missing hardware setup")
    coldplug_policy(dest)


def preflight(direct):
    print("Testing driver extraction in RAM before any disk writes...")
    with tempfile.TemporaryDirectory(dir="/tmp") as staging:
        unpack(Path(staging), direct)
    print("PASS driver extraction in RAM")


def account():
    user = input("New username (lowercase, US keyboard): ")
    require(re.fullmatch("[a-z][a-z0-9_-]{0,30}", user) and not any(
        line.startswith(user + ":") for db in ("/etc/passwd", "/etc/group")
        for line in Path(db).read_text().splitlines()), "invalid or reserved username")
    return user, prompt_secret()


def populate(user, password, direct=False, rootid="", dest=DEST):
    print("Copying a fresh Ubuntu desktop. Keep power connected.")
    run("rsync", "-aHAXx", "--numeric-ids",
        *("--exclude=/" + x for x in ("dev", "sys", "proc", "run", "tmp", "mnt", "media")),
        "/", str(dest) + "/")
    for d in ("dev", "sys", "proc", "run", "tmp", "mnt", "media", "boot"):
        (dest / d).mkdir(exist_ok=True)
    (dest / "tmp").chmod(0o1777)
    unpack(dest, direct)
    print("Configuring Chinese desktop, input method and local account...")
    with contextlib.ExitStack() as s:
        for d in ("dev", "sys", "proc", "run/media"):
            s.enter_context(mounted("/" + d, dest / d, "", True))
        (dest / "run/l420-new-root").touch(exist_ok=False)
        run("chroot", dest, "/bin/bash", "/run/media/target", user, "direct" if direct else "loop", rootid)
        run("chroot", dest, "chpasswd", input=f"{user}:{password}\n".encode())
    (dest / "run/l420-new-root").unlink()
    (dest / "run/l420-dpkg.log").unlink(missing_ok=True)
    require(not (dest / "etc/machine-id").read_bytes(), "machine-id not reset")
    for name in ("usr/bin/gnome-shell", "usr/lib/systemd/systemd",
                 "usr/lib/aarch64-linux-gnu/fcitx5/libwowtype.so",
                 "home/" + user + "/.config/user-dirs.dirs"):
        require((dest / name).is_file(), "incomplete target")
    os.sync()


def digest(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").digest()


def install(dev, token, user, password):
    require(identify() == dev and inspect(dev) == token and power(), "device or power changed")
    boot = str(dev) + "2"
    data = str(dev) + "5"
    boot_id = blk(boot, "UUID")
    opts = "rw,noatime,nodev,nosuid,noexec"
    with mounted(boot, BOOT, opts), mounted(data, DATA, opts):
        free_paths()
        FOLDER.mkdir(mode=0o700)
        with IMAGE.open("xb") as f:
            os.fchmod(f.fileno(), 0o600)
            os.posix_fallocate(f.fileno(), 0, SIZE)
            os.fsync(f.fileno())
        loop = output("losetup", "--find", "--show", "--nooverlap", IMAGE)
        try:
            require(re.fullmatch(r"/dev/loop[1-9][0-9]*", loop) and
                    int(output("blockdev", "--getsize64", loop)) == SIZE and
                    Path("/sys/block", Path(loop).name, "loop/backing_file").read_text().strip() == str(IMAGE),
                    "loop backing file mismatch")
            run("mkfs.ext4", "-q", "-b", "4096", "-E", "nodiscard", "-L", "L420Ubuntu", loop)
            rootid = blk(loop, "UUID")
            with mounted(loop, DEST, "rw,noatime"):
                populate(user, password)
            print("Checking the new filesystem...")
            run("e2fsck", "-fn", loop)
        finally:
            run("losetup", "-d", loop)
        require(power() and u.from_path(dev, runtime=True) == token, "power or identity changed")
        BOOTDIR.mkdir(mode=0o700)
        for name in ("Image", "initrd.gz"):
            shutil.copyfile(MEDIA / name, BOOTDIR / name)
        draft = BOOTDIR / "menu"
        draft.write_text(menu(boot_id, token, rootid))
        draft.chmod(0o600)
        os.sync()
    with mounted(boot, BOOT, opts):
        for name in ("Image", "initrd.gz"):
            require(digest(MEDIA / name) == digest(BOOTDIR / name), "boot file verification")
        require(draft.read_text() == menu(boot_id, token, rootid), "menu verification")
        os.link(draft, MENU)  # atomic, fails on any existing name
        os.sync()
    print("INSTALL COMPLETE. Power off, remove USB and boot Ubuntu. Original GRUB entries retained.")


def main():
    require(os.geteuid() == 0 and os.getppid() == 1 and
            output("findmnt", "-no", "FSTYPE", "--target", "/") == "squashfs",
            "must boot the L420 installer")
    dev = identify()
    modes = [a for a in Path("/proc/cmdline").read_text().split() if a.startswith("l420.mode=")]
    mode = modes[0] if len(modes) == 1 else "l420.mode=check"
    if mode not in ("l420.mode=install", "l420.mode=full"):
        if u.from_path(dev, runtime=True).startswith("0103"):
            print("PASS board + UFS + dual GPT + direct ext4 root (3 partitions).")
            print("CHECK ONLY. Already installed layout. Both install paths are blocked.")
            return
    token = inspect(dev)
    print("PASS board + dual GPT + factory ext4")
    full = mode == "l420.mode=full"
    with mounted(str(dev) + "2", BOOT, "ro,noload,nodev,nosuid,noexec"), \
            mounted(str(dev) + "5", DATA, "ro,noload,nodev,nosuid,noexec"):
        free_paths(full=full)
    print("PASS boot hook and free space. No disk writes yet.")
    if not full and mode != "l420.mode=install":
        print("CHECK ONLY. No changes. AC power detected:", power())
        return
    require(power(), "connect the charger before installing")
    if full:
        import full as direct
        print(f"ERASE internal UFS {dev} partitions 3-5: OS, recovery and ALL data.")
        print("Keeps EFI and boot partitions. Replaces GRUB menu. No undo.")
        print("Direct Ubuntu 474.16 GiB. Keep AC and USB connected.")
        require((MEDIA/"extras.tar").is_file(), "missing hardware package")
        print("Driver pack:", (MEDIA/"edition").read_text().strip())
    else:
        print("Adds a 32 GiB Ubuntu file to DATA. No repartitioning. Back up first.")
    preflight(full)
    user, password = account()
    if full:
        if input("Type ERASE L420 to permanently replace the OS and DATA: ") != "ERASE L420":
            print("Cancelled. Nothing written.")
            return
        direct.install(sys.modules[__name__], dev, token, user, password)
        return
    if input("Type INSTALL L420 to proceed: ") != "INSTALL L420":
        print("Cancelled. Nothing written.")
        return
    install(dev, token, user, password)


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError, EOFError, KeyboardInterrupt) as exc:
        print("STOP:", exc)
        sys.exit(1)
