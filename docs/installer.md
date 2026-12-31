# 制作 L420 安装 U 盘 · v0.4.0-preview

适用于**华为擎云 L420 KLVV-W5821D、Kirin 9006C、原厂 512 GB UFS 五分区**。安装环境使用厂商 5.4 内核，安装完成后运行 Ubuntu 26.04.1 ARM64 和 Linux `6.18.68-l420-rc21`。建议仅在可恢复的机器上试用。请先独立备份文件和准备恢复介质。旧安装已中断请先读[中断说明](resume.md)。

## 先选安装方式

| U 盘菜单 | 会改变什么 | 适用条件 |
| --- | --- | --- |
| 1 · Read-only compatibility check | 默认项，只读校验，现有三分区会显示已安装布局 | 每台机器先运行一次 |
| 2 · Install alongside factory OS | 第五分区新建 `/.l420-ubuntu26/root.ext4`，第二分区新增启动目录和 `grub/custom.cfg` | DATA 至少空余 36 GiB，需要保留原系统 |
| 3 · ERASE OS, recovery and DATA | **删除第 3、4、5 分区中的系统、恢复和所有数据**，新建约 474.16 GiB 的 ext4 根分区，替换第二分区里的 GRUB 菜单 | 已备份目标机并备有独立恢复盘，接受数据丢失 |

全盘模式只改变内部 UFS LUN3 的系统空间。保留第 1 分区 EFI、第 2 分区启动文件系统和其他 LUN。先写备份 GPT 再写主 GPT，每一步刷盘回读。开始格式化后没有自动回滚。旧分区中的剩余内容没有安全擦除。两种安装都需要 /boot 至少空余 128 MiB。已有自定义菜单或本项目安装目录会阻止写入。

## 1. 生成安装镜像，无需编译

在一台能联网的 Linux 电脑上制作，目标机可离线安装。建议用 Ubuntu 24.04 或 26.04，需 Bash、Python 3.11 以上、sudo 权限和本地 Linux 文件系统上至少 **35 GiB** 空间。使用普通账号操作。准备一只可清空的 **8 GB 或更大 U 盘**。

### 准备两张原始 ISO

从可信来源自行取得下面两张文件，放入 `~/Downloads`。第二张必须是华为麒麟 9006C 专版，用于本地提取引导和固件。通用 ARM64 或 x86 版本无法使用。程序按内容校验，任何一张不匹配都会停止。

| 原始 ISO | SHA-256 |
| --- | --- |
| `ubuntu-26.04.1-desktop-arm64.iso` | `c54d196489d3c867975fb3bbb72ca52ec2e137456e305481f81096304e4d2517` |
| `Kylin-Desktop-V10-SP1-2403-update1-Wayland-Release-Retail-HW-kirin9006c-20240910-ARM64.iso` | `2a6fe6a8f7fc88849b013358498586d797ec2c8bb90cf5cce4dc50c0b0a097ac` |

### 下载并运行工具

打开终端执行下面两段命令。第一段安装制盘工具。第二段下载[预编译工具包](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.4.0-preview)、核对 SHA-256 后解包并启动。文件名和路径与上面一致时无需编辑。不要用 sudo 运行 `./make-usb`，只在程序请求解包 Ubuntu 时输入制作电脑的 sudo 密码。

~~~bash
sudo apt update && sudo apt install ca-certificates curl python3 binutils dpkg util-linux fdisk \
  7zip squashfs-tools dosfstools mtools cpio gzip tar gnome-disk-utility
~~~

~~~bash
(
  set -eu
  mkdir "$HOME/L420-tools-0.4.0"
  cd "$HOME/L420-tools-0.4.0"
  url=https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.4.0-preview
  kit=l420-usb-kit-v0.4.0-preview
  curl -fSL --retry 3 -O "$url/$kit.tar.gz"
  curl -fSL --retry 3 -O "$url/SHA256SUMS"
  awk -v f="$kit.tar.gz" '$2==f' SHA256SUMS | sha256sum --strict -c -
  tar -xzf "$kit.tar.gz"
  cd "$kit"
  ./make-usb
)
~~~

两张 ISO 在别处或已改名时，先下载、校验和解压，在工具包目录指定两个文件和一个**尚不存在**的输出目录。下面的路径需要自行替换。

~~~bash
./make-usb /path/to/Ubuntu.iso /path/to/Kylin-HW.iso "$HOME/L420-USB-v0.4.0-preview"
~~~

程序只生成普通文件。工具包内有预编译的内核驱动包、UFS、合盖和背光模块。首次另下载约 202 MiB 输入法、浏览器及媒体依赖，逐个校验后缓存到 `~/.cache/l420-usb`（遵循 `XDG_CACHE_HOME`）。可将 `L420_CACHE` 设为绝对路径复用缓存。锁定的软件包若已下架，请等待清单更新，勿跳过校验。失败后可换一个新输出目录重新运行。安装镜像含本地提取的原厂文件，请勿公开上传。

## 2. 校验后写入 U 盘

~~~bash
cd "$HOME/L420-USB-v0.4.0-preview" &&
sha256sum -c L420-Ubuntu-26.04.1-v0.4.0-preview.img.sha256
~~~

看到 `OK` 后打开 GNOME「磁盘」，按型号和容量选中 **U 盘**，从菜单选择「恢复磁盘映像」，选上一步生成的 `.img`，核对目标后再开始。完成后安全弹出。直接复制文件无法启动。此操作会覆盖 U 盘分区表和前 4 GiB，剩余空间可能仍有旧数据，交给他人请用没有私人资料的盘。

## 3. 在目标机安装

1. 确认目标是原厂五分区的 KLVV-W5821D。备份后让原系统正常关机，插上充电器和安装 U 盘。开机按 F12，选择 USB。菜单和密码使用美式键位。
2. 默认第一项校验安装文件、板号、UFS LUN3、主备 GPT、文件系统及空间。原厂布局通过并显示 `CHECK ONLY` 后，按回车关机。若显示 `Already installed layout`，两个安装项均已禁用。看到 `STOP` 请记录原文。不要尝试手动改分区绕过检查。
3. 再从 U 盘启动，按上表选择第二或第三项。先在内存中试解驱动，看到 `PASS driver extraction in RAM` 后输入新的小写用户名和两遍密码。密码限 10 到 128 个可打印 ASCII 字符，不能有冒号。输入时不会回显。并存安装需输入 `INSTALL L420`。**全盘安装只有输入 `ERASE L420` 才会格式化**。其余输入均取消。
4. 确认后自动复制桌面、配置系统、校验根文件系统和启动文件。不要中途拔盘或断电。只有同时看到 `INSTALL COMPLETE` 和 `Installer exit=0` 才表示安装阶段完成。按回车关机，等电源灯熄灭后拔盘，再开机。
5. 用刚创建的密码首次登录。全盘模式可从右上角连接自己的无线网络。检查触控板、Fn 指示灯熄灭时的亮度键、摄像头、网口及蓝牙。扩展版请低音量试音。进入“Firefox（L420 图形加速）”前请先退出普通 Firefox。
6. 扩展版可在首个账号的本机终端执行 `sudo l420-enroll`。确认 `ENROLL` 后反复轻触电源键。看到录入成功后先用 Super+L 测试锁屏，保留密码登录。该工具只尝试新增一个空槽位，不会覆盖现有记录。实际新设备录入和冷启动认证仍需验证。

## 桌面和驱动范围

- 默认中文、北京时间、英文用户目录、WowType 中文输入（Ctrl+空格切换）。Firefox 使用 Mozilla ARM64 软件包及独立签名密钥的软件源，更新优先级仅给浏览器和中文语言包。mpv 默认软件解码，图片和 PDF 用系统查看器。Snap 和 SSH 服务默认禁用。
- 全盘模式包含 RTL8168 和 Hi1105 启动服务，网络由 NetworkManager 管理。无线按中国大陆配置，身份和校准从目标机读取。冷启动请接电，备好 USB 网卡。并存模式使用软件渲染和外接网络，不要移动 DATA 中的根文件。
- 整机挂起、休眠可能卡死，默认禁用。空闲 5 分钟息屏锁屏。全盘模式下合盖传感器正常加载后可锁屏并关闭背光，扩展坞模式例外。**合盖后仍然运行，请先关机再装包。**
- 公开版使用软件渲染。Mali-G78、内置扬声器和麦克风、指纹、蓝牙 RFCOMM 属于可选的全盘本地扩展。仅已备齐[清单](../installer/components.lock)全部匹配文件的开发者可在构建前设置 `L420_COMPONENTS` 为该专用目录的绝对路径。不要指定系统根目录、用户目录或他机备份。盘上的 `edition` 标明版本。V600 视频硬解尚未完成。
- 不内置账户、远程维护入口、无线密码、蓝牙配对、指纹或浏览器资料。首次联网、配对和录入需要在新机上完成。

## 回退和故障处理

- 全盘安装的第二个内置启动项 `basic graphics, no extras` 可跳过图形加速、无线、指纹和音频服务。它不能恢复被删除的数据。格式化中断或启动失败时需要独立救援介质。
- 并存安装可在 GRUB 选原系统。在原系统或救援环境核实第二分区挂载点后，将安装器新增的 `/boot/grub/custom.cfg` 改名即可取消 Ubuntu 默认启动。删除根文件会丢失新系统的数据。
- 反馈只需提供失败阶段和错误文字。不要提交分区标识、账户、密码、无线地址、指纹数据、完整引导配置或原始设备树。更多情况见[验证范围](validation.md)。
