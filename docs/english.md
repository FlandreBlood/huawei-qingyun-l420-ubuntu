# Huawei QingYun L420 for Linux 6.18

Experimental ARM64 board support for the Huawei QingYun L420, KLVV-W5821D, Kirin 9006C. One reference machine booted Ubuntu 26.04.1 LTS from internal UFS, with a Wayland desktop and fingerprint login. This repository contains source code, tests and diagnostics. No installation image or machine-specific data is included.

## Offline USB installer preview

See [the installer guide](installer.md) for the exact ISO hashes and command. On a Linux host run `./installer/build Ubuntu.iso Kylin-HW.iso NEW_DIRECTORY` as an ordinary user with sudo access. Write the resulting local image to a spare USB drive. The first entry checks compatibility without writing. The second requires AC, a local account and the exact phrase `INSTALL L420` before creating a 32 GiB loop-backed Ubuntu installation alongside the factory OS. Keep an independent recovery disk.

Only KLVV-W5821D with the original five-partition 512 GB UFS layout is targeted. A second physical installation remains unverified. Expect software rendering and use USB networking. The reference laptop's full peripheral stack is not included. The public download omits proprietary boot files and firmware.

## Prebuilt ARM64 package

[Download the driver kit](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview) and verify it against SHA256SUMS. It contains the patched kernel, matching kernel modules, 38 external drivers and the generic Hi1105 tables. Run `sudo apt install ./l420-driver-kit_0.1.1-1_arm64.deb` on ARM64, then `l420-drivers verify` and `l420-drivers check`. The package stages files only. It never switches kernels, loads modules or changes boot entries. Stock 5.4 cannot load these modules. No UFS profile, complete boot media or proprietary runtime is included.

`l420-drivers prepare` creates a new directory named `L420-kit`, incorporating six verified files from the current machine's `/vendor`. Alternatively, supply `--from ./hw-kv-conn_2023.12.05_arm64.deb` from the Kylin 2403 Update1 Kirin 9006C media. This step is local and does not execute vendor scripts. Do not redistribute the resulting directory. See [prebuilt guide](prebuilt.md).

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
- Hi1105 WLAN shares hardware with Bluetooth. See [the Hi1105 guide](../drivers/wifi/README.md) for how to build the lookup tables from the included coefficients. Radio calibration and addresses must come from the destination device. The tested configuration targets mainland China.
- The fingerprint module is a transport only. Matching TEE, vendor HAL and desktop services are required. Enroll on the destination machine.
- UFS is separate. A runtime profile binds a shared module to both GPT copies and the target ext4 UUID. Only the last partition in one of two known layouts may be exposed. Do not share GRUB parameters or alter partitions to pass the guard.
- A standard ARM64 ISO, a stock kernel or loading all modules in sequence will not reproduce the reference system. Use a separate test environment first. No V600 hardware video decode claim is made.

[Hardware bring-up](second-machine.md) · [UFS](ufs.md) · [Wireless](../drivers/wifi/README.md) · [Contributing](../CONTRIBUTING.md)
