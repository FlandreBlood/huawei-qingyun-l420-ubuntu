# SPDX-License-Identifier: GPL-2.0-only
# Prepended only to the QEMU installer. Simulate missing newer arm64
# syscalls in the USB environment, including openat2 (437). The second
# boot uses the normal 6.18 ABI. This does not emulate every 5.4 change.
import ctypes
import errno
import struct

libc = ctypes.CDLL(None, use_errno=True)
# Load seccomp_data.nr, return ENOSYS for >=436, otherwise allow.
rules = [(0x20, 0, 0, 0), (0x35, 0, 1, 436),
         (6, 0, 0, 0x50000 | errno.ENOSYS), (6, 0, 0, 0x7fff0000)]
code = ctypes.create_string_buffer(b"".join(struct.pack("HBBI", *i) for i in rules))
prog = ctypes.create_string_buffer(struct.pack("HP", len(rules), ctypes.addressof(code)))
if (libc.prctl(38, 1, 0, 0, 0) or libc.prctl(22, 2, ctypes.byref(prog), 0, 0)
        or libc.syscall(437, -1, 0, 0, 0) != -1 or ctypes.get_errno() != errno.ENOSYS):
    raise RuntimeError("missing virtual installer ABI filter")
print("VM: openat2 unavailable during installation")
