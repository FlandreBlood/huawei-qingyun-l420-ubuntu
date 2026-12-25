# Huawei QingYun L420 for Linux 6.18

Experimental ARM64 board support for the Huawei QingYun L420, KLVV-W5821D, Kirin 9006C. One reference machine booted Ubuntu 26.04.1 LTS from internal UFS, with a Wayland desktop and fingerprint login. This repository contains source code, tests and diagnostics. No installation image or machine-specific data is included.

## Read-only checks on the target

~~~sh
make probe
tools/check-firmware /vendor
tools/status
~~~

Stop on an unknown model, a board mismatch or missing information. A successful probe does not certify storage or firmware compatibility. The L460 and other SKUs are untested.

## Cross-build on an Ubuntu host

~~~sh
sudo apt install build-essential gcc-aarch64-linux-gnu bc bison flex \
    libelf-dev libssl-dev python3 xz-utils patch kmod rsync
make test
make kernel TARBALL="$HOME/Downloads/linux-6.18.68.tar.xz" JOBS=8
make JOBS=8
~~~

The script checks the expected source archive, applies the platform and GPU patches and builds the kernel and in-tree modules. Use `make KDIR=/path/to/patched-kernel-output` for an existing matching build. External modules are built under `drivers/`. Nothing is installed automatically.

## Integration boundaries

- The reference setup uses a board-specific EFI handoff, initramfs, clock and power sequencing, Mesa integration and vendor services. Preserve the target machine's own firmware and recovery path.
- Hi1105 WLAN shares hardware with Bluetooth. See [the Hi1105 guide](../drivers/wifi/README.md) for the additional external lookup table required by the source release. Radio calibration and addresses must come from the destination device. The tested configuration targets mainland China.
- The fingerprint module is a transport only. Matching TEE, vendor HAL and desktop services are required. Enroll on the destination machine.
- UFS is intentionally separate. The checker reads both GPT copies and validates a single supported geometry. A generated header binds the module to the actual disk and filesystem. Do not reuse headers or modules across machines. Never change partitions merely to pass the check.
- A standard ARM64 ISO, a stock kernel or loading all modules in sequence will not reproduce the reference system. Use a separate test environment first. No V600 hardware video decode claim is made.

[Hardware bring-up](second-machine.md) · [UFS](ufs.md) · [Wireless](../drivers/wifi/README.md) · [Contributing](../CONTRIBUTING.md)
