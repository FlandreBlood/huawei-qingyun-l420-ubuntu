# 为另一台擎云 L420 制作 Ubuntu 安装 U 盘

**v0.2.1-preview 仅供有恢复手段的同型号设备试用。** 支持检查的目标是华为擎云 L420 KLVV-W5821D、Kirin 9006C、原厂 512 GB UFS 五分区、独立 ext4 的 `/boot` 和 DATA。已经整盘改装过的机器会被安装器拒绝。L460、其他板号、容量、加密卷和空盘不适用。

### 安装效果

- 离线安装 Ubuntu 26.04.1 ARM64 GNOME，使用配套的 Linux 6.18.68。厂商 5.4 内核只用于从 U 盘运行安装程序。
- 保留现有分区、EFI 和原系统。安装器在第五分区新建 `/.l420-ubuntu26/root.ext4`，预分配 32 GiB，Ubuntu 根目录在这个文件内。至少留出 36 GiB 可用空间。不要在原系统中移动这个文件或格式化 DATA。
- 在第二分区新增 `/l420-ubuntu26/` 和 `/grub/custom.cfg`。需要至少 128 MiB 可用空间和支持加载该文件的原厂 GRUB。启动菜单默认选 Ubuntu，等 12 秒。不会改写 `grub.cfg`、NVRAM 或 UFS 分区表。
- 新用户使用简体中文、Fcitx 5 和 WowType 0.7.19，按 Ctrl+空格切换。Desktop、Downloads、Documents、Pictures 等八个目录使用英文名。账号和密码在目标机现场设置。无预设登录账号、SSH 服务、调试中继、配网信息或指纹记录。
- 使用软件渲染；预置内屏、输入、背光、EC 和 USB 模块。请准备 USB 有线网卡或手机 USB 网络共享。**原型机上的内置 Wi-Fi、蓝牙、板载有线、音频、指纹、GPU 加速和 Firefox 尚未集成到这套通用安装流程**。仅复制内核模块不能完成这些适配。Snap 暂时禁用。请勿用发行版通用内核替换配套内核。
- 已在一台改为三分区的 L420 上验证 USB 启动和布局保护。完整安装流程已在虚拟机验证，尚缺第二台原厂机器的安装、画面交接、正常关机和再次开机记录。请先备份目标机文件并准备好原厂恢复介质。

## 1. 在 Linux 上制作镜像

已有可信的本地 `.img` 和对应的 `.sha256` 可直接跳到第 2 步。公开发布的是[制作工具和通用模块](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.2.1-preview)。出于原厂文件的分发限制，需在本地提供两张安装 ISO。无需编译内核。请使用可信来源，精确匹配以下版本，文件可改名。

| 原始 ISO | SHA-256 |
| --- | --- |
| `ubuntu-26.04.1-desktop-arm64.iso` | `c54d196489d3c867975fb3bbb72ca52ec2e137456e305481f81096304e4d2517` |
| `Kylin-Desktop-V10-SP1-2403-update1-Wayland-Release-Retail-HW-kirin9006c-20240910-ARM64.iso` | `2a6fe6a8f7fc88849b013358498586d797ec2c8bb90cf5cce4dc50c0b0a097ac` |

用普通用户在具有至少 35 GiB 可用空间的本地 Linux 文件系统工作，保持联网。解包和压缩基础系统时需 sudo 保留属主、权限和扩展属性。程序仅在新建的输出目录中制作常规文件，不会选择或写入 U 盘。

~~~bash
sudo apt install git curl python3 dpkg util-linux fdisk 7zip \
  squashfs-tools dosfstools mtools cpio gzip
git clone --branch v0.2.1-preview --depth 1 https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu.git
cd huawei-qingyun-l420-ubuntu
./installer/build \
  "$HOME/Downloads/ubuntu-26.04.1-desktop-arm64.iso" \
  "$HOME/Downloads/Kylin-Desktop-V10-SP1-2403-update1-Wayland-Release-Retail-HW-kirin9006c-20240910-ARM64.iso" \
  "$HOME/L420-USB-26"
~~~

也可从发布页解压源码包，进入对应目录后执行同一个 `./installer/build`。下载走 HTTPS，校验驱动包、UFS 模块及 [44 个输入法相关包](../installer/packages.lock)。离线构建可把同名文件放入一个绝对路径目录，设置 `L420_CACHE` 指向它。缓存里的文件同样须通过哈希校验。构建结果包含本地提取的原厂引导、安装内核和固件，请勿直接上传到公开仓库。

## 2. 写入一只可以清空的 U 盘

~~~bash
cd "$HOME/L420-USB-26"
sha256sum -c L420-Ubuntu-26.04.1-v0.2.1-preview.img.sha256
~~~

校验成功后，用 GNOME「磁盘」选择 **8 GB 以上、可清空的 U 盘**，再次核对型号和容量。在磁盘菜单选「恢复磁盘映像」，选择 `.img` 文件，确认写入，结束后安全弹出。原 U 盘上的数据会丢失。不能把镜像当普通文件复制到 U 盘。镜像只使用前 4 GiB，交给他人前请确保余下空间没有自己的旧数据。

## 3. 在目标机安装

1. 先让原系统正常关机。接好充电器和安装 U 盘，按电源后按 F12，选择 USB 启动。菜单和密码输入使用英文及美式键位。
2. 默认第一项 `Read-only compatibility check` 校验介质、板号、UFS LUN3、两份 GPT、ext4 状态、空余空间和引导条件。出现 `CHECK ONLY` 且显示电源已连接再继续。出现 `STOP` 请记下错误并停止，勿跳过检查或改分区。检查完成后按回车关机。
3. 再次从 U 盘启动，选择第二项 `Install alongside factory OS`。输入新用户名，设置并重复输入密码。密码为 10 到 128 个可打印 ASCII 字符，不能包含冒号，不会回显。输入 `INSTALL L420` 并回车才开始写入。输入其他文字会取消。此后自动复制桌面、离线装包、生成本机存储配置并检查新文件系统，最后启用启动菜单。
4. 等到 `INSTALL COMPLETE` 和 `Installer exit=0`，按回车关机。完全关机后拔 U 盘再开机。先检查桌面、输入和网络，再测试正常关机与第二次开机。**不要在没有恢复介质时删除旧系统。**

## 回退和故障处理

- 选择原系统的 GRUB 菜单项。要取消 Ubuntu 默认启动，在原系统或救援环境核实内部第二分区的挂载点。只将安装器新增的 `/boot/grub/custom.cfg` 改名为 `custom.cfg.disabled`，原厂配置保留不变。
- 中断时可能保留未完成的两个目录。安装器拒绝覆盖既有文件。核对目录、备份数据、确认未挂载及未被 loop 使用后才考虑手动清理。移除根文件会删除新系统中的所有用户数据。
- 常见阻断条件包括缺少 AC 状态、卷没有正常卸载、GRUB 未加载 custom.cfg、已有自定义菜单、非原厂布局。提交反馈请只发阶段和错误文字，不要附带磁盘标识、账户、密码、网络信息、整份引导配置或原始设备树。
