# 为另一台擎云 L420 制作 Ubuntu 安装 U 盘

**v0.3.2-preview 仅供有恢复手段的同型号设备试用。** 支持检查的目标是华为擎云 L420 KLVV-W5821D、Kirin 9006C、原厂 512 GB UFS 五分区、独立 ext4 的 `/boot` 和 DATA。已经整盘改装过的机器会被安装器拒绝。L460、其他板号、容量、加密卷和空盘不适用。

旧版 v0.3.1-preview 在安装内核缺少新系统调用时可能在解包阶段停止。已确认第三项并停在 `drivers.tar` 的设备请先读[中断续装说明](resume.md)。新版本在任何分区写入或格式化之前用 BusyBox 在内存中试解驱动包。

## 先选安装方式

| U 盘菜单 | 会改变什么 | 适用条件 |
| --- | --- | --- |
| 1 · Read-only compatibility check | 默认项，只读校验，现有三分区会显示已安装布局 | 每台机器先运行一次 |
| 2 · Install alongside factory OS | 第五分区新建 `/.l420-ubuntu26/root.ext4`，第二分区新增启动目录和 `grub/custom.cfg` | DATA 至少空余 36 GiB，需要保留原系统 |
| 3 · ERASE OS, recovery and DATA | **删除第 3、4、5 分区中的系统、恢复和所有数据**，新建约 474.16 GiB 的 ext4 根分区，替换第二分区里的 GRUB 菜单 | 已备份目标机并备有独立恢复盘，接受数据丢失 |

全盘模式只改变内部 UFS LUN3 的系统空间。保留第 1 分区 EFI、第 2 分区启动文件系统和其他 LUN。先写备份 GPT 再写主 GPT，每一步刷盘回读。开始格式化后没有自动回滚。旧分区中的剩余内容没有安全擦除。两种安装都需要 /boot 至少空余 128 MiB。已有自定义菜单或本项目安装目录会阻止写入。

## 系统与驱动

- 离线安装 Ubuntu 26.04.1 ARM64 GNOME 和 Linux 6.18.68。厂商 5.4 内核仅用于 U 盘安装阶段。默认中文桌面，八个用户文件夹使用 Desktop、Downloads、Pictures 等英文名，Ctrl+空格切换 Fcitx 5 与 WowType。Snap 暂时禁用，请勿用通用内核替换板级内核。
- 两种安装都有内屏、键盘热键、触控板、背光、电池、USB 和 UVC 摄像头支持。并存模式使用软件渲染和外接网络，不能移动根文件。
- **全盘模式**从第三分区直接启动。公开构建版额外部署 RTL8168 和 Hi1105 无线服务，由 NetworkManager 管理连接。无线配置按中国大陆验证，设备地址和校准从本机 EEPROM 读取。冷启动建议接电，电量不足、供电或时钟检查失败时部分服务会停止。请备好 USB 网卡。
- **本地扩展版**还会部署 Mali-G78 图形库、Panfrost 模块、Firefox 中文版及加速入口、内置扬声器和麦克风、指纹与 TEE 服务，以及蓝牙免提所需的 RFCOMM 模块。需要本地匹配的 [扩展组件](../installer/components.lock)。这些组件并未全部公开。构建脚本只接受列表中的指定文件和散列。缺少组件时默认构建公开版，指定组件目录后校验失败会停机。显卡渲染与视频解码是两项功能，V600 硬件视频解码尚未通过验收。
- 两个版本均无预置登录账号、远程管理中继、无线密码、蓝牙配对、指纹记录或个人浏览器数据。新机首次使用需要自行联网、配对和录入。不同设备的存储配置与校准文件不能互换。

## 1. 在 Linux 上制作镜像

已有可信的本地 `.img` 和对应的 `.sha256` 可直接跳到第 2 步。公开发布的是[制作工具和通用模块](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.3.2-preview)。出于原厂文件的分发限制，需在本地提供两张安装 ISO。无需编译内核。请使用可信来源，精确匹配以下版本，文件可改名。

| 原始 ISO | SHA-256 |
| --- | --- |
| `ubuntu-26.04.1-desktop-arm64.iso` | `c54d196489d3c867975fb3bbb72ca52ec2e137456e305481f81096304e4d2517` |
| `Kylin-Desktop-V10-SP1-2403-update1-Wayland-Release-Retail-HW-kirin9006c-20240910-ARM64.iso` | `2a6fe6a8f7fc88849b013358498586d797ec2c8bb90cf5cce4dc50c0b0a097ac` |

用普通用户在具有至少 35 GiB 可用空间的本地 Linux 文件系统工作，保持联网。解包和压缩基础系统时需 sudo 保留属主、权限和扩展属性。程序仅在新建的输出目录中制作常规文件，不会选择或写入 U 盘。

~~~bash
sudo apt install git curl python3 binutils dpkg util-linux fdisk 7zip \
  squashfs-tools dosfstools mtools cpio gzip
git clone --branch v0.3.2-preview --depth 1 https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu.git
cd huawei-qingyun-l420-ubuntu
./installer/build \
  "$HOME/Downloads/ubuntu-26.04.1-desktop-arm64.iso" \
  "$HOME/Downloads/Kylin-Desktop-V10-SP1-2403-update1-Wayland-Release-Retail-HW-kirin9006c-20240910-ARM64.iso" \
  "$HOME/L420-USB-26"
~~~

也可从发布页解压源码包，进入对应目录后执行同一个 `./installer/build`。下载走 HTTPS，校验驱动包、UFS 模块及 [44 个输入法相关包](../installer/packages.lock)。离线构建可把同名文件放入一个绝对路径目录，设置 `L420_CACHE` 指向它。缓存里的文件同样须通过哈希校验。构建结果包含本地提取的原厂引导、安装内核和固件，请勿直接上传到公开仓库。

若已在本地备齐所有扩展件，在执行构建命令前设置 `export L420_COMPONENTS=/absolute/path/to/components`。其中 `sound/`、`gpu/`、`fp/`、`radio/` 和 `packages/` 的相对路径分别对应锁定清单。不要把当前系统的根目录或用户目录传给构建器。制作后可查看 U 盘根目录的 `edition` 判断版本。两种构建的文件名相同，应分目录存放并分别校验。

## 2. 写入一只可以清空的 U 盘

~~~bash
cd "$HOME/L420-USB-26"
sha256sum -c L420-Ubuntu-26.04.1-v0.3.2-preview.img.sha256
~~~

校验成功后，用 GNOME「磁盘」选择 **8 GB 以上、可清空的 U 盘**，再次核对型号和容量。在磁盘菜单选「恢复磁盘映像」，选择 `.img` 文件，确认写入，结束后安全弹出。原 U 盘上的数据会丢失。不能把镜像当普通文件复制到 U 盘。镜像只使用前 4 GiB，交给他人前请确保余下空间没有自己的旧数据。

## 3. 在目标机安装

1. 确认目标是原厂五分区的 KLVV-W5821D。备份后让原系统正常关机，插上充电器和安装 U 盘。开机按 F12，选择 USB。菜单和密码使用美式键位。
2. 默认第一项校验安装文件、板号、UFS LUN3、主备 GPT、文件系统及空间。原厂布局通过并显示 `CHECK ONLY` 后，按回车关机。若显示 `Already installed layout`，两个安装项均已禁用。看到 `STOP` 请记录原文。不要尝试手动改分区绕过检查。
3. 再从 U 盘启动，按上表选择第二或第三项。输入新用户名和两遍密码。密码限 10 到 128 个可打印 ASCII 字符，不能有冒号。输入时不会回显。并存安装需输入 `INSTALL L420`。**全盘安装只有输入 `ERASE L420` 才会格式化**。其余输入均取消。
4. 确认后自动复制桌面、配置系统、校验根文件系统和启动文件。不要中途拔盘或断电。只有同时看到 `INSTALL COMPLETE` 和 `Installer exit=0` 才表示安装阶段完成。按回车关机，等电源灯熄灭后拔盘，再开机。
5. 用刚创建的密码首次登录。从右上角选择自己的无线网络。检查触控板、Fn 指示灯熄灭时的亮度键、摄像头、网口及蓝牙。扩展版请低音量试音。进入“Firefox（L420 图形加速）”前请先退出普通 Firefox。
6. 扩展版可在首个账号的本机终端执行 `sudo l420-enroll`。确认 `ENROLL` 后反复轻触电源键。看到录入成功后先用 Super+L 测试锁屏，保留密码登录。该工具只尝试新增一个空槽位，不会覆盖现有记录。实际新设备录入和冷启动认证仍需验证。

## 指纹与蓝牙检查

- 扩展版的指纹服务会向桌面发送验证开始通知。锁屏后按空格，看到指纹提示再把指腹放平。若提示不匹配，抬手后按新提示尝试。若验证已经结束，可按 Esc 后重新唤醒输入框，也可用密码。提示内容取决于 GNOME 和语言包。
- 只有收到新的、明确的采集质量提示时才会在本轮时限内重试，最多两次。取消、通信失败和过期结果不会成为成功认证。锁屏仍需当前验证匹配成功。详见 [fprintd 的验证状态说明](https://fprint.freedesktop.org/fprintd-dev/Device.html)。
- 扩展版多了 `radio/rfcomm.ko`，需与当前内核及蓝牙核心一起构建并匹配清单。它支持免提协议使用的 RFCOMM 套接字。可用 `grep RFCOMM /proc/net/protocols` 和 `bluetoothctl show` 检查。音频通话需连接耳机另测。
- 以下命令只显示服务状态和指纹验证分类，不显示录入内容。请勿公开完整的原厂指纹日志。

~~~bash
systemctl is-active fprintd kl-fp23-bio bluetooth
journalctl -b -u fprintd -o cat --no-pager | grep '^verify-' | tail
~~~

## 回退和故障处理

- 全盘安装的第二个内置启动项 `basic graphics, no extras` 可跳过图形加速、无线、指纹和音频服务。它不能恢复被删除的数据。格式化中断或启动失败时需要独立救援介质。
- 并存安装可在 GRUB 选原系统。在原系统或救援环境核实第二分区挂载点后，将安装器新增的 `/boot/grub/custom.cfg` 改名即可取消 Ubuntu 默认启动。删除根文件会丢失新系统的数据。
- 反馈只需提供失败阶段和错误文字。不要提交分区标识、账户、密码、无线地址、指纹数据、完整引导配置或原始设备树。更多情况见[验证记录](validation.md)。
