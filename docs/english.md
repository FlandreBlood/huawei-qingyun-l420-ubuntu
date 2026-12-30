# Huawei QingYun L420 for Linux 6.18

Experimental ARM64 board support for the Huawei QingYun L420, KLVV-W5821D, Kirin 9006C. One reference machine booted Ubuntu 26.04.1 LTS from internal UFS, with a Wayland desktop and fingerprint login. This repository contains source code, tests and diagnostics. No installation image or machine-specific data is included.

## Offline USB installer preview

Use v0.3.2-preview or later for new media. If option 3 on v0.3.1-preview stopped at `drivers.tar` with `Function not implemented`, keep the original stick and [check the recovery procedure](resume.md). The original OS and data partitions have already been replaced. Stop if data recovery is required.

See [the installer guide](installer.md) for the exact ISO hashes and command. On a Linux host run `./installer/build Ubuntu.iso Kylin-HW.iso NEW_DIRECTORY` as an ordinary user with sudo access. Write the resulting local image to a spare USB drive. The first entry checks compatibility without writing. The second requires AC, a local account and the exact phrase `INSTALL L420` before creating a 32 GiB loop-backed Ubuntu installation alongside the factory OS. Keep an independent recovery disk.

The third entry, `ERASE OS, recovery and DATA`, permanently replaces partitions 3–5 and updates the boot menu after the operator enters `ERASE L420`. It preserves the ESP and boot partition. Only the original five-partition 512 GB KLVV-W5821D layout is eligible. The default checker recognizes an existing direct installation and prevents reinstalling over it.

Direct installations include NetworkManager integration for Ethernet and Hi1105. The optional extended build needs the locally held files listed in `installer/components.lock`. It adds desktop and Firefox rendering, audio, RFCOMM sockets and fingerprint verification with bounded retries for explicit capture-quality feedback. The public release omits these binary components, proprietary boot files and firmware. Physical installation on a second laptop remains unverified.

## Integration boundaries

- The reference setup uses a board-specific EFI handoff, initramfs, clock and power sequencing, Mesa integration and vendor services. Preserve the target machine's own firmware and recovery path.
- Hi1105 WLAN shares hardware with Bluetooth. See [the Hi1105 guide](../drivers/wifi/README.md) for how to build the lookup tables from the included coefficients. Radio calibration and addresses must come from the destination device. The tested configuration targets mainland China.
- The fingerprint module is a transport only. Matching TEE, vendor HAL and desktop services are required. Enroll on the destination machine.
- UFS is separate. A runtime profile binds a shared module to both GPT copies and the target ext4 UUID. Only the last partition in one of two known layouts may be exposed. Do not share GRUB parameters or alter partitions to pass the guard.
- A standard ARM64 ISO, a stock kernel or loading all modules in sequence will not reproduce the reference system. Use a separate test environment first. No V600 hardware video decode claim is made.

[Hardware bring-up](second-machine.md) · [UFS](ufs.md) · [Wireless](../drivers/wifi/README.md) · [Contributing](../CONTRIBUTING.md)
