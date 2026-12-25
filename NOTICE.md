# Sources and licensing

New project code is available under [GPL-2.0-only](LICENSE) unless a file specifies another license. Preserve the copyright notices, SPDX identifiers and applicable terms of upstream and adapted files. No rights to vendor binaries are granted.

- Base kernel and in-tree drivers — [Linux kernel source](https://www.kernel.org/), version 6.18.68. The archive is supplied locally by the person building the kernel. The source checksum in `tools/kernel-build` is a version check.
- Panfrost G78 model support — [Pixel 6a COPR kernel changes](https://github.com/BOPOHA/pixel6a-copr/commit/cce8f0720e6fe2717e3cc1567751eb3c61badfa6). L420-specific power, binding and rendering changes are included in the patch series. [Mesa reference](https://github.com/BOPOHA/pixel6a-copr/commit/1cd2c0afe896c3f526d63bbaf647a13aa8f98f3a).
- Platform and peripheral references — [Kirin 9000 kernel tree](https://github.com/stuff233/android_kernel_Huawei_Kirin9000/tree/55788179), Linux PCI, DRM, I²C, HID and Bluetooth subsystems. The Huawei PCIe API header retains its upstream GPL notice.
- The project is independent of Huawei, Canonical and the Linux kernel maintainers. Product names identify the tested hardware and software.
