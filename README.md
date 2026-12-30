# Huawei QingYun L420 Linux drivers

**Kirin 9006C · KLVV-W5821D · ARM64 · Linux 6.18.68**

Out-of-tree drivers and kernel patches for the Huawei QingYun L420. Tested on one laptop with Ubuntu 26.04.1 LTS. [English quick start](docs/english.md) · [Hi1105 Wi-Fi / Bluetooth](drivers/wifi/README.md) · [Storage](docs/ufs.md)

华为擎云 L420 的社区驱动移植。包含 Hi1105 双频 Wi-Fi、蓝牙、Mali-G78、PCIe、键盘热键、UFS 等驱动源码和 Linux 补丁。可从源码构建，当前为 **开发者预览**。

> 已在一台 KLVV-W5821D 上从内置盘启动 GNOME 并完成指纹登录。完整实机环境还使用了目标机固件、板级校准、厂商服务和专用 initramfs。预编译包还需集成到目标机的启动环境中，不能直接刷机。L460、其他 SKU 和不同容量的 UFS 尚未验证。

## 安装 Ubuntu 到另一台 L420

**旧安装盘请先停用安装项。** 如果 v0.3.1-preview 第三项已经在解包 `drivers.tar` 时返回 `Function not implemented`，请保留原 U 盘，按[中断续装说明](docs/resume.md)处理。此时原系统分区已经替换。

**[制作安装 U 盘](docs/installer.md) · [v0.3.2-preview 下载](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.3.2-preview)**

仅支持 **KLVV-W5821D、512 GB、原厂五分区**。用两张指定 ISO 在 Linux 上制作安装盘，无需编译。默认第一项只读检查。第二项在 DATA 上保留原系统并安装 32 GiB Ubuntu。**第三项删除原系统、恢复和数据分区**，保留 EFI、启动分区和板级固件，建立约 474.16 GiB 的 Ubuntu 根分区。用户在现场创建账号并确认清盘。

公开构建版的全盘模式包含内屏、热键、触摸板、背光、电池、摄像头、板载以太网、Wi-Fi 和蓝牙启动流程。简体中文桌面使用英文目录和 WowType。**扩展版需要另备本地组件**，增加音频、指纹、蓝牙 RFCOMM、Mali 和 Firefox。公开附件不含整盘镜像、厂商二进制、未发布的扩展模块或个人配置。

已做 ARM64 虚拟安装测试。原型机已运行内置 Ubuntu，但第二台原厂机器的完整安装、冷启动和驱动验收仍待实测。请先阅读[验证范围](docs/validation.md)。

## 免编译下载

**[下载 ARM64 驱动包 .deb](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.1.1-preview/l420-driver-kit_0.1.1-1_arm64.deb)** · [校验文件与源码](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview) · **[使用说明](docs/prebuilt.md)**

驱动包提供配套内核、内核模块、38 个板级驱动和 Hi1105 通用表。配合原机 `/vendor` 目录或麒麟华为专版里的无线安装包，可以在本地生成驱动目录。安装 `.deb` 只放置文件和检查工具，不会切换内核或改写引导。独立使用该包时仍需单独集成 UFS 和桌面服务。

~~~sh
# 在 ARM64 目标机上下载并按说明校验后执行
sudo apt install ./l420-driver-kit_0.1.1-1_arm64.deb
l420-drivers verify
l420-drivers check
~~~

## 从源码开始

在待检查的华为上运行以下命令。检查不需要 root，不加载驱动，也不修改分区。

~~~sh
git clone https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu.git
cd huawei-qingyun-l420-ubuntu
make probe
~~~

只要有一项 `STOP`，请保留原系统并核对型号、设备树和板号。五项 `OK` 只代表平台相符。下一步请看 [另一台机器的适配流程](docs/second-machine.md)。

## 支持进度

| 子系统 | 参考机验证结果 | 源码和边界 |
| --- | --- | --- |
| 平台 | 8 核在线，GNOME Wayland 可登录 | [内核补丁](kernel)，SP805、IOMMU、SMMU、pstore |
| Hi1105 Wi-Fi | NetworkManager 连接 2.4 / 5 GHz，测试过 WPA2-PSK | [FullMAC](drivers/wifi)，依赖板级配置、设备固件和随预编译包提供的通用表 |
| 蓝牙 | 扫描、配对、A2DP 播放 | [蓝牙](drivers/bluetooth)，和 Wi-Fi 共用电源与总线 |
| 有线 | 板载千兆网口与 SSH | [PCIe RC0](drivers/ether)，配合 r8169 |
| 图形 | 内屏、亮度、Mali-G78 桌面渲染 | [G3D](drivers/g3d)、[Panfrost 补丁](kernel/0002-panfrost-g78.patch)，需适配用户态 |
| 输入 | 键盘、触摸板、手势、Fn 图标层 | [I²C HID](drivers/input)、[热键](drivers/hotkeys)，F3 由键盘控制 |
| 电源 | 电池、充放电状态 | [EC 和背光](drivers/display)，休眠和长期续航待测 |
| 指纹 | 原厂录入记录可用于登录和锁屏解锁 | [硬件传输层](drivers/fingerprint)，需匹配的 TEE、HAL 和桌面认证服务 |
| 音频和摄像头 | 参考机上验证过扬声器、麦克风和摄像头 | [音频时钟和供电](drivers/audio)，未发布完整音频栈 |
| UFS | 独立 ext4 根分区冷启动、写入和回读 | [运行时校验](docs/ufs.md)，可复用同一模块 |
| V600 | 未完成视频硬件解码 | GPU 合成成功不能证明 4K 视频硬解 |

## 构建

Ubuntu x86_64 主机交叉编译示例。需要 Python 3.9+、GCC、Kbuild 工具和与补丁匹配的 [Linux 6.18.68 源码包](https://www.kernel.org/)。在干净目录构建，保留较多磁盘空间给含调试信息的中间文件。

~~~sh
sudo apt install build-essential gcc-aarch64-linux-gnu bc bison flex \
    libelf-dev libssl-dev python3 xz-utils patch kmod rsync
make test
make kernel TARBALL="$HOME/Downloads/linux-6.18.68.tar.xz" JOBS=8
make JOBS=8
~~~

`make kernel` 核对源包摘要，解压至 `build/linux`，应用两组补丁，编译 ARM64 Image 和内核模块。输出在 `build/out`。`make` 编译 `drivers/` 下的外置模块。在 ARM64 本机上自动选择本地编译器。已构建相同内核时也可直接指定构建输出目录。

~~~sh
make KDIR=/path/to/patched-kernel-output
find drivers -name '*.ko' -print
make clean KDIR=/path/to/patched-kernel-output
~~~

仅有发行版内核头文件不足以构建这些模块。`make clean` 清除外置模块构建产物。仓库没有全局 `make install`。只有配套安装器部署指定服务。平台使用特定的总线接管顺序，不能将编译出的全部模块直接插入当前内核。UFS 默认排除。

## 诊断与反馈

- `make test` 在构建机运行机型检查、GPT 模拟测试和 Wi-Fi、PCIe、热键的主机端测试，无需访问设备。
- `tools/status` 在目标机汇总可识别模块和错误计数。`absent` 只表示该模块当前未加载。
- `tools/check-firmware /vendor` 在本地比对六个通用固件和配置文件。它不会导出 MAC 或射频校准值。
- [实测范围和已知限制](docs/validation.md) · [问题反馈](CONTRIBUTING.md) · [来源和许可证](NOTICE.md)

非华为官方项目。提交问题时请勿附带原始磁盘、设备树、账户、密钥、Wi-Fi 配置或生物识别信息。
