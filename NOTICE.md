# Sources and licensing

New project code is available under [GPL-2.0-only](LICENSE) unless a file specifies another license. Preserve the copyright notices, SPDX identifiers and applicable terms of upstream and adapted files. No rights to vendor binaries are granted.

- Base kernel and in-tree drivers — [Linux kernel source](https://www.kernel.org/), version 6.18.68. The archive is supplied locally by the person building the kernel. The source checksum in `tools/kernel-build` is a version check.
- Panfrost G78 model support — [Pixel 6a COPR kernel changes](https://github.com/BOPOHA/pixel6a-copr/commit/cce8f0720e6fe2717e3cc1567751eb3c61badfa6). L420-specific power, binding and rendering changes are included in the patch series. [Mesa reference](https://github.com/BOPOHA/pixel6a-copr/commit/1cd2c0afe896c3f526d63bbaf647a13aa8f98f3a).
- Platform and peripheral references — [Kirin 9000 kernel tree](https://github.com/stuff233/android_kernel_Huawei_Kirin9000/tree/55788179), Linux PCI, DRM, I²C, HID and Bluetooth subsystems. The Huawei PCIe API header retains its upstream GPL notice.
- The project is independent of Huawei, Canonical and the Linux kernel maintainers. Product names identify the tested hardware and software.

## Hi1105 numeric lookup tables

`drivers/wifi/coefficients.txt` contains the 23 generic arrays from [WenHao2130-TeaHouse/android_kernel_huawei_kirin9000, revision 11399ea8](https://github.com/WenHao2130-TeaHouse/android_kernel_huawei_kirin9000/tree/11399ea8aa8f58f7b3e5e672bc3e1acece3066fe/drivers/connectivity/hi11xx/hi1105/wifi/hmac). Source files are `hmac_cali_arr_init.c` and `hmac_cali_mgmt.c`. The [kernel tree's COPYING](https://github.com/WenHao2130-TeaHouse/android_kernel_huawei_kirin9000/blob/11399ea8aa8f58f7b3e5e672bc3e1acece3066fe/COPYING) specifies GPL-2.0-only for kernel code. These files contain no separate license notices. The arrays were selected, reordered and converted to decimal text on 2026-12-25. Run `tools/build-matrix --upstream /path/to/hmac /path/to/new.txt` to regenerate the editable data from the pinned files. The converter checks both input digests. No per-device coefficients are included.

## Binary releases

The Linux source tarball, this project's source archive (including configuration, patches and build scripts) and checksums are available together at [v0.1.1-preview](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview). The build instructions are in `docs/prebuilt.md`. Kernel files retain their upstream licensing. The firmware importer reads only user-supplied local inputs. Vendor firmware and user-space binaries are not distributed here.

## Offline installer

The v0.2.1-preview UFS module uses the same Linux source and kernel configuration. Its driver sources are under `drivers/ufs`. The installer extracts OEM EFI, the temporary installation kernel and six firmware/configuration files from local media. These components and the assembled image are excluded from the public release. The [package list](installer/packages.lock) pins Ubuntu ports downloads and [WowType](https://github.com/Gloridust/WowType/releases/tag/v0.7.19) by SHA-256. Third-party software remains subject to its respective terms. No vendor binaries are needed for the synthetic UFS tests.

The v0.3.1-preview installer uses local media for the additional Hi1105 configuration files. Its optional extended path also imports selected audio, TEE and fingerprint runtimes from the same pinned OEM ISO. `installer/components.lock` describes additional local inputs, including modified modules, graphics libraries and browser packages. It grants no redistribution rights. The local image, per-machine runtime data and those optional inputs are not release assets.

## USB kit v0.4.0-preview

The kit repackages the unchanged [v0.1.1-preview driver package and matching sources](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview) and the [v0.2.1-preview UFS module](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.2.1-preview). The new backlight and lid modules use the same patched kernel and configuration. Their source is in [drivers/display](drivers/display). Follow the kernel build instructions in the README, then run `make L420_LID=1`. The packaging script `tools/package-usb` reads the four pinned binaries from a local folder and exports the audited Git commit.

The installer fetches Mozilla Firefox and the repository verification key from packages.mozilla.org, and Ubuntu packages including mpv from ports.ubuntu.com. See [the media lockfile](installer/media.lock) and [input checksums](installer/prebuilt.lock). The extended build now requires the local files pinned in `installer/components.lock` for GPU, audio, fingerprint and RFCOMM support. No personal data, assembled media or OEM payloads are release inputs.
