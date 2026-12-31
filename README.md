# 华为擎云 L420 · Ubuntu 26.04.1 安装工具与驱动

**KLVV-W5821D · Kirin 9006C · 512 GB UFS · ARM64 · Linux 6.18.68**

[下载免编译工具包](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.4.0-preview/l420-usb-kit-v0.4.0-preview.tar.gz) · [校验文件和版本说明](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.4.0-preview) · [制作安装 U 盘](docs/installer.md) · [English](docs/english.md)

## 给另一台 L420 安装 Ubuntu

**v0.4.0-preview 是社区试用版。** 仅支持上述型号的原厂五分区布局。请先备份重要资料，备好独立恢复盘。请勿在 L460、其他板号、空盘或已经改过分区的机器上尝试。

1. 在 Linux 电脑上按[制作说明](docs/installer.md)准备两张指定的 ISO 和工具包。校验解压后运行 `./make-usb`。无需 Git、编译器或内核源码。
2. 用 GNOME「磁盘」将生成的 `.img` 恢复到可清空的 8 GB 或更大 U 盘。目标 L420 插电，按 F12 选 U 盘，先运行默认的只读检查。
3. 确认通过后，第二项可保留原系统，在 DATA 上安装 32 GiB Ubuntu。**第三项会删除原系统、恢复分区和 DATA 的所有文件**，保留 EFI 和启动分区。账号和密码在安装现场创建。

**公开版**含中文桌面、英文目录、WowType、Firefox、mpv 和看图、PDF 默认程序。全盘模式还配置板载网口、Hi1105 双频 Wi-Fi、蓝牙和合盖锁屏。并存模式请准备 USB 网卡。**整机待机和休眠已禁用，合盖仍会耗电，装包前请关机。**

Mali-G78 加速、内置音频、指纹和蓝牙 RFCOMM 需要额外的本地组件。公开工具包不会提供这些组件、原厂固件、整盘镜像或个人设置。请先看[验证范围和限制](docs/validation.md)。在两台同型号机器上验证过部分修复，本版从新制 U 盘到实机首次登录的完整流程待复测。

旧版 U 盘请停用安装功能。已经开始清盘并遇到 `STOP` 的设备请保留现场，见[中断说明](docs/resume.md)。已能使用 Ubuntu 的机器无需为这一版重装。

## 开发者单独取用驱动

**[下载 ARM64 驱动包 .deb](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.1.1-preview/l420-driver-kit_0.1.1-1_arm64.deb)** · [校验文件与源码](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview) · **[使用说明](docs/prebuilt.md)**

驱动包提供配套内核、内核模块、38 个板级驱动和 Hi1105 通用表。配合原机 `/vendor` 目录或麒麟华为专版里的无线安装包，可以在本地生成驱动目录。安装 `.deb` 只放置文件和检查工具，不会切换内核或改写引导。独立使用该包时仍需单独集成 UFS 和桌面服务。

~~~sh
# 在 ARM64 目标机上下载并按说明校验后执行
sudo apt install ./l420-driver-kit_0.1.1-1_arm64.deb
l420-drivers verify
l420-drivers check
~~~

## 识别机型

在待检查的华为上运行以下命令。检查不需要 root，不加载驱动，也不修改分区。

~~~sh
git clone https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu.git
cd huawei-qingyun-l420-ubuntu
make probe
~~~

只要有一项 `STOP`，请保留原系统并核对型号、设备树和板号。五项 `OK` 只代表平台相符。下一步请看 [另一台机器的适配流程](docs/second-machine.md)。

## 驱动移植情况（含本地扩展）

| 子系统 | 参考机验证结果 | 源码和边界 |
| --- | --- | --- |
| 平台 | 8 核在线，GNOME Wayland 可登录 | [内核补丁](kernel)，SP805、IOMMU、SMMU、pstore |
| Hi1105 Wi-Fi | NetworkManager 连接 2.4 / 5 GHz，测试过 WPA2-PSK | [FullMAC](drivers/wifi)，依赖板级配置、设备固件和随预编译包提供的通用表 |
| 蓝牙 | 扫描、配对、A2DP 播放 | [蓝牙](drivers/bluetooth)，和 Wi-Fi 共用电源与总线 |
| 有线 | 板载千兆网口与 SSH | [PCIe RC0](drivers/ether)，配合 r8169 |
| 图形 | 内屏、亮度、Mali-G78 桌面渲染 | [G3D](drivers/g3d)、[Panfrost 补丁](kernel/0002-panfrost-g78.patch)，需适配用户态 |
| 输入 | 键盘、触摸板、手势、Fn 图标层 | [I²C HID](drivers/input)、[热键](drivers/hotkeys)，F3 由键盘控制 |
| 电源 | 电池、充放电、合盖锁屏 | [EC 和背光](drivers/display)，整机待机可能卡死 |
| 指纹 | 原厂录入记录可用于登录和锁屏解锁 | [硬件传输层](drivers/fingerprint)，需匹配的 TEE、HAL 和桌面认证服务 |
| 音频和摄像头 | 参考机上验证过扬声器、麦克风和摄像头 | [音频时钟和供电](drivers/audio)，未发布完整音频栈 |
| UFS | 独立 ext4 根分区冷启动、写入和回读 | [运行时校验](docs/ufs.md)，可复用同一模块 |
| V600 | 未完成视频硬件解码 | GPU 合成成功不能证明 4K 视频硬解 |

## 构建

Ubuntu x86_64 主机交叉编译示例。需要 Python 3.11+、GCC、Kbuild 工具和与补丁匹配的 [Linux 6.18.68 源码包](https://www.kernel.org/)。在干净目录构建，保留较多磁盘空间给含调试信息的中间文件。

~~~sh
sudo apt install build-essential gcc-aarch64-linux-gnu bc bison flex \
    libelf-dev libssl-dev python3 xz-utils patch kmod rsync
make test
make kernel TARBALL="$HOME/Downloads/linux-6.18.68.tar.xz" JOBS=8
make JOBS=8 L420_LID=1
~~~

`make kernel` 核对源包摘要，解压至 `build/linux`，应用两组补丁，编译 ARM64 Image 和内核模块。输出在 `build/out`。`make` 编译 `drivers/` 下的外置模块。在 ARM64 本机上自动选择本地编译器。已构建相同内核时也可直接指定构建输出目录。

~~~sh
make KDIR=/path/to/patched-kernel-output
find drivers -name '*.ko' -print
make clean KDIR=/path/to/patched-kernel-output
~~~

仅有发行版内核头文件不足以构建这些模块。`make clean` 清除外置模块构建产物。仓库没有全局 `make install`。只有配套安装器部署指定服务。平台使用特定的总线接管顺序，不能将编译出的全部模块直接插入当前内核。UFS 单独执行 `make ufs`。不加 `L420_LID=1` 时省略合盖模块。制作旧版 .deb 请使用[对应版本的源码](docs/prebuilt.md)。

## 诊断与反馈

- `make test` 在构建机运行机型检查、GPT 模拟测试和 Wi-Fi、PCIe、热键的主机端测试，无需访问设备。
- `tools/status` 在目标机汇总可识别模块和错误计数。`absent` 只表示该模块当前未加载。
- `tools/check-firmware /vendor` 在本地比对六个通用固件和配置文件。它不会导出 MAC 或射频校准值。
- [实测范围和已知限制](docs/validation.md) · [问题反馈](CONTRIBUTING.md) · [来源和许可证](NOTICE.md)

非华为官方项目。提交问题时请勿附带原始磁盘、设备树、账户、密钥、Wi-Fi 配置或生物识别信息。
