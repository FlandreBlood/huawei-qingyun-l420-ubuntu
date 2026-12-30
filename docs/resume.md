# L420 第三项在 drivers.tar 中断后如何续装

仅用于 **KLVV-W5821D、512 GB**，且已在 v0.3.1-preview 指定扩展安装盘上确认过第三项全盘安装。停止时的最后几行应同时包含 `drivers.tar`、`Function not implemented` 和 `Installer exit=1`。出现其他错误请保留照片单独排查。

此时原系统、恢复和 DATA 分区已被替换，原文件系统已格式化。续装不能找回旧数据。**如有数据要抢救，先关机，停止写入。** 确认机主同意继续安装 Ubuntu，再按以下步骤操作。已成功安装、运行过的机器不要使用本流程。

## 在 Debian 13 上加两个文件

1. 在原报错屏幕看到 `Press ENTER to power off` 后按回车。华为完全关机后拔 U 盘，接到 Debian 电脑。只接一只 `L420KIT`，让文件管理器挂载它。如果提示格式化，取消。
2. 下载 [L420-Resume.sh](https://github.com/FlandreBlood/huawei-qingyun-l420-ubuntu/releases/download/v0.3.2-preview/L420-Resume.sh) 到 Debian 电脑本地。可以离线转发这一个文件。不要改名或用编辑器另存。打开文件所在文件夹，在这里打开终端，以普通用户运行下面两行。

~~~bash
echo 'd409196df3750e8bec26432f1135b0290f799c1c3bc55c61f7c757fef98a5dfa  L420-Resume.sh' | sha256sum -c - &&
bash ./L420-Resume.sh
~~~

3. 等待 `PASS L420 USB RESUME` 再安全弹出。脚本检查 USB 路径、卷标、分区大小、原始启动内存盘和离线文件清单，只新增根目录的 `fix.cfg` 和 `fix.gz`。已存在且内容不同会拒绝覆盖。脚本无需联网，不修改 Debian 电脑的启动设置。

遇到 `STOP` 或校验失败请保留输出。特定扩展盘的清单哈希以 `00fd4d57` 开头，其他构建即使同名也会被拒绝。不要移除检查。

## 在中断的华为上续装

1. 接好电源，只保留这一只安装 U 盘。开机按 F12 选择 U 盘。看到原来的三个菜单项时，**按字母 c**。在 `grub>` 后输入以下命令并按回车。不要再选第三项。

~~~text
configfile /fix.cfg
~~~

2. 确认出现 `L420 RESUME`，等安装器校验 U 盘、主备 GPT、原启动分区、未配置的根分区和供电，并在内存中试解包。看到 `PASS interrupted install` 后重新创建用户名并输入两遍密码。用户名以小写英文字母开头，只用小写字母、数字、下划线和连字符。密码用 10 到 128 个可打印 ASCII 字符，不能有冒号，使用美式键盘，输入无回显。
3. 只在续装提示下输入 **`RESUME L420`** 并回车。出现 `ERASE L420` 表示进错了，直接回车取消。新系统在第三分区暂存，检查完成后替换第二分区的启动菜单。保留 EFI、当前分区表和根分区 UUID。上一次未完成的 Ubuntu 文件留在 `/.l420-before-resume`，虚拟盘实测约占 4.6 GiB。该目录不包含原厂系统备份。
4. 等待 **`INSTALL COMPLETE` 和 `Installer exit=0` 同时出现**，按回车关机。等电源灯完全熄灭，拔 U 盘再开机，用新密码登录。遇到异常请拍最后一屏，不要反复安装。照片请避开密码等私人信息。

## 开发者复核

在对应源码树中运行 `installer/recovery/build /path/to/new-output` 可从脚本重建修复包。它不分发原厂内核、Ubuntu 根文件系统或驱动二进制。GRUB 加载原来的安装内存盘和只包含脚本的第二个内存盘。原 U 盘的默认启动流程保持不变。此修复只供续装。给其他原厂机器做新安装时应使用 [v0.3.2-preview 或更新的制盘程序](installer.md)。
