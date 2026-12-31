#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Resolve the fixed, public inputs of a USB kit. Never search the running OS."""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent


def inputs():
    seen = set()
    for lock in ("prebuilt.lock", "packages.lock", "media.lock"):
        for line in (HERE / lock).read_text(encoding="ascii").splitlines():
            sha, filename, url = line.split()
            if (not re.fullmatch("[0-9a-f]{64}", sha) or filename in seen
                    or not re.fullmatch(r"[a-zA-Z0-9][a-zA-Z0-9_~+.-]*", filename)
                    or not url.startswith("https://")):
                raise ValueError(f"Invalid or repeated input in {lock}: {filename}")
            seen.add(filename)
            yield sha, filename, url


def check(path, sha):
    with path.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != sha:
            raise ValueError(f"SHA256 mismatch: {path.name}")


def fetch(item, cache, bundled, dest):
    sha, name, url = item
    target = dest / name
    try:
        for folder in (bundled, cache):
            path = folder / name
            if path.is_file() and not path.is_symlink():
                shutil.copyfile(path, target)
                check(target, sha)
                return name
        with tempfile.TemporaryDirectory(dir=cache) as td:
            part = Path(td) / name
            subprocess.run(["curl", "-q", "--proto", "=https", "--proto-redir", "=https",
                            "-fsSL", "--retry", "3", "--connect-timeout", "20",
                            "--max-time", "600", "-o", part, url], check=True)
            check(part, sha)
            shutil.copyfile(part, target)
            part.replace(cache / name)
        return name
    except (OSError, ValueError, subprocess.CalledProcessError) as err:
        raise RuntimeError(f"{name}: {err}") from err


def main():
    if os.geteuid() == 0:
        raise ValueError("Do not run as root")
    default = Path(os.environ.get("XDG_CACHE_HOME") or Path.home()/".cache") / "l420-usb"
    cache = Path(os.environ.get("L420_CACHE") or default)
    if not cache.is_absolute():
        raise ValueError("L420_CACHE must be an absolute path")
    cache.mkdir(mode=0o700, parents=True, exist_ok=True)
    dest = Path("transfer")
    dest.mkdir()
    rows = list(inputs())
    with ThreadPoolExecutor(max_workers=5) as pool:
        def get(item):
            return fetch(item, cache, HERE.parent/"prebuilt", dest)
        for i, name in enumerate(pool.map(get, rows), 1):
            print(f"[{i}/{len(rows)}] OK {name}", flush=True)


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, RuntimeError) as err:
        sys.exit(f"STOP: {err}\nCheck network and cached files. Retry with a new output folder.")
