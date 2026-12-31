# Ubuntu on the Huawei QingYun L420

[Download the USB kit and checksums](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.4.0-preview) · [ISO hashes and commands](installer.md) · [Board support](second-machine.md)

This community preview targets **KLVV-W5821D, Kirin 9006C, 512 GB UFS with the original five partitions**. Back up the target and prepare separate recovery media. Do not try this on an L460, a blank drive or a machine with modified partitions. The exact new installation flow still needs a fresh hardware test.

1. On Linux with Bash, sudo, Python 3.11+ and 35 GiB free, install the prerequisites in the [guide](installer.md). Get both listed ISOs locally. Check the kit against `SHA256SUMS` and unpack it. Run `./make-usb` as a regular user with both files in `~/Downloads`, or run `./make-usb Ubuntu.iso Kylin-HW.iso NEW_DIRECTORY`. No compilation required. Allow about 202 MiB of additional downloads.
2. Verify the generated image with its .sha256 file. Restore the image to an expendable USB drive of at least 8 GB using GNOME Disks. This overwrites the USB partition table. On the target, connect AC power, press F12 and boot the USB drive. Run default option 1 first. Stop on any error.
3. Boot the USB again. Option 2 creates a 32 GiB installation on DATA alongside the factory OS, with 36 GiB free required. It asks for `INSTALL L420`. **Option 3 permanently replaces partitions 3–5 including the OS, recovery and DATA** after `ERASE L420`. It retains the EFI and boot partitions and replaces the GRUB menu. Use US keyboard layout to create a local account. Keep power and USB connected until `INSTALL COMPLETE` and `Installer exit=0`. Press Enter to power off, remove USB when off and start the computer.
4. The desktop defaults to Simplified Chinese, English folders and WowType. Ctrl+Space toggles input. Both modes include Firefox and mpv. Direct installations add Ethernet, Wi-Fi, Bluetooth and a lid switch. Radio setup targets mainland China. Alongside installations need external networking. SSH and Snap are disabled.

The public kit uses software rendering. The optional local direct installation needs additional components for Mali, internal audio, RFCOMM and fingerprint authentication. V600 decoding is unfinished. Suspend and hibernation are disabled after hangs. **Closing the lid can lock the screen while the laptop keeps running. Shut down before packing.** Power-off still needs hardware retesting.

If an earlier installation stopped after erasure, keep the original media and [stop further writes](resume.md). An existing three-partition layout is deliberately blocked. Report the step and sanitized error only.

[UFS](ufs.md) · [Wireless](../drivers/wifi/README.md) · [Limitations](validation.md) · [Contributing](../CONTRIBUTING.md)
