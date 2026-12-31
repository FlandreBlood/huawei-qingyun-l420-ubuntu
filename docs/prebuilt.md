# L420 免编译驱动包

[下载 ARM64 驱动包](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.1.1-preview/l420-driver-kit_0.1.1-1_arm64.deb) · [版本说明与校验文件](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/tag/v0.1.1-preview)

适用参考机为华为擎云 L420 KLVV-W5821D、Kirin 9006C、Linux `6.18.68-l420-rc21`。这是为准备启动介质和系统集成提供的预编译包。**安装包本身不会让原厂 5.4 或其他 Ubuntu 内核获得驱动，也不会安装完整系统。** 如果只想给正常使用的电脑更新 Wi-Fi，请不要替换内核或手动加载模块。

制作启动 U 盘请直接看[新版制盘说明](installer.md)。以下内容面向单独集成驱动的开发者。复现这个旧版软件包请先检出对应的 `v0.1.1-preview` 源码。

## 下载安装

从同一版本下载 `l420-driver-kit_0.1.1-1_arm64.deb` 和 `SHA256SUMS`，在下载目录运行以下命令。只需下载这两个文件。

~~~sh
grep '  l420-driver-kit_0.1.1-1_arm64.deb$' SHA256SUMS | sha256sum --strict -c - &&
sudo apt install ./l420-driver-kit_0.1.1-1_arm64.deb
~~~

然后检查包和本机。

~~~sh
l420-drivers verify
l420-drivers check
~~~

- `verify` 离线核对包内文件和模块数量。
- `check` 只读核对五项平台信息和正在运行的内核版本。`STOP` 表示机型不符或信息不全。即使全部通过，也要核对设备树、启动参数和内核构建。
- 在原厂系统上会报告内核版本不同，属于预期情况。可以准备材料，不能把 6.18 模块加载到 5.4。
- 软件包只安装到 `/usr/lib/l420-driver-kit`、`/usr/share/doc/l420-driver-kit` 和 `/usr/bin/l420-drivers`。不带安装钩子，不修改 GRUB、EFI、当前系统的模块目录、启动服务或分区。已有可用系统无需安装。

## 获取这台机器的原厂无线固件

在普通用户可写的目录中操作，**以下方式任选其一**。输出必须是新目录。工具在本地处理数据，无网络请求。

**这台电脑还有原厂系统和 `/vendor` 目录**，先尝试以下命令。

~~~sh
l420-drivers prepare --out "$HOME/L420-kit"
~~~

**手上有麒麟 V10 2403 Update1 Kirin 9006C 华为专版安装盘**，从文件管理器打开镜像，在 `third-party/klvv` 中找到 `hw-kv-conn_2023.12.05_arm64.deb`。把该文件复制到当前目录后运行以下命令，无需安装这个原厂包。

~~~sh
l420-drivers prepare --from ./hw-kv-conn_2023.12.05_arm64.deb --out "$HOME/L420-kit"
~~~

`--from` 也接受已挂载的安装盘根目录、原机的 `vendor` 目录，或包含 `vendor` 的目录。想先检查输入文件时，将 `prepare` 改为 `firmware` 并去掉 `--out`。版本或 SHA-256 不匹配会停止，不能通过修改清单跳过检查。

工具只从匹配的本地输入复制六个已知文件。不会安装原厂软件包、执行其脚本、复制账户、无线密码、设备地址、逐机射频校准或指纹。请勿公开或转发生成的 `L420-kit` 目录。

## 手上只有 x86_64 构建机时

在 Debian 或 Ubuntu 的新目录中运行以下命令可以直接解包，不需要安装 ARM64 软件或交叉编译器。请先按上面的步骤校验下载文件。

~~~sh
mkdir l420-offline &&
dpkg-deb -x ./l420-driver-kit_0.1.1-1_arm64.deb l420-offline &&
./l420-offline/usr/bin/l420-drivers verify
~~~

运行 `./l420-offline/usr/bin/l420-drivers prepare --from ./hw-kv-conn_2023.12.05_arm64.deb` 可在当前目录生成 `L420-kit`。构建机上不需要通过目标机检测。

## 得到了什么

| 生成目录中的路径 | 内容 |
| --- | --- |
| `boot/Image` 和 `boot/config-*` | 针对参考板编译的 ARM64 内核及配置 |
| `lib/modules/6.18.68-l420-rc21/kernel/` | 同次构建的内核模块，包含 Panfrost、cfg80211、蓝牙等 |
| `lib/modules/6.18.68-l420-rc21/extra/l420/` | 38 个板级模块，含无线、键盘、触摸板、显示、电源和指纹硬件接口等 |
| `vendor/firmware/hi1105/pilot/kl-matrix.bin` | 源自公开内核代码的 23 张通用表 |
| `vendor/` 下其余 6 个文件 | 从用户提供的匹配版本本地导入 |

**此目录不能直接覆盖系统根目录或写入硬盘。** 还需要目标机对应的引导交接、initramfs、板级加载顺序、原机无线身份及校准、指纹 TEE 和用户态、音频服务、桌面图形组件等。这个独立 .deb 不含 UFS。新版[制盘工具包](installer.md)另附通用 UFS 模块，安装时生成的运行参数绑定目标机，不能跨机复制。请先在可恢复的外部介质测试。

[另一台设备的适配流程](second-machine.md) · [UFS 边界](ufs.md) · [无线说明](../drivers/wifi/README.md) · [已验证范围](validation.md)

## 卸载

~~~sh
sudo apt remove l420-driver-kit
~~~

卸载不会删除你导出的本地目录。

## 给维护者

构建需要发布页中的同版内核源码压缩包和项目源码，两者同时提供。以下为 HP 上的交叉构建示例。使用干净的项目副本，路径不要含空格。

~~~sh
export SOURCE_DATE_EPOCH=1767225600
export KBUILD_BUILD_TIMESTAMP='Thu Jan  1 00:00:00 UTC 2026'
export KBUILD_BUILD_VERSION=1
export KCFLAGS="-ffile-prefix-map=$PWD=/build/l420 -fdebug-prefix-map=$PWD=/build/l420 -g0"
export KAFLAGS="-fdebug-prefix-map=$PWD=/build/l420"
make test
make kernel TARBALL="$HOME/Downloads/linux-6.18.68.tar.xz" JOBS=8
make JOBS=8
tools/package-drivers build/out out
~~~

脚本仅收录 `packaging/modules.list` 中的 38 个外置模块。内核自带模块按 `modules.order` 选取，去除调试段后在隔离目录执行 `depmod`。发行包不含针对参考设备生成的头文件、原始固件包、磁盘镜像或启动介质。
