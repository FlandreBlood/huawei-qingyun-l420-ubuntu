# L420 UFS 存储适配

v0.2.0-preview 的 `kl_ufs_stage.ko` 可在同一板型的不同设备间复用。安装时从目标盘生成运行参数，不再将某台机器的 GPT 校验值和文件系统 UUID 编入模块。真机模块仍检查设备树、UFS 控制器、电源和厂商留下的队列位置。在原生 UFS 驱动已占用控制器时不要手动加载。

## 支持范围

只接受 KLVV-W5821D 的 Kirin 9006C、板号 `0x233d93`、LUN3、共 124692480 个 4096 字节逻辑块。下表描述识别规则，请勿据此手工改分区。工具和驱动均检查两份 GPT 的边界、表项、校验和、一致性、类型及最后一个 ext4 的大小与标识。

| 分区 | 起始块 | 原厂五分区块数 | 三分区块数 |
|---|---:|---:|---:|
| EFI | 256 | 131072 | 131072 |
| boot | 131328 | 262144 | 262144 |
| 3 | 393472 | 31077120 | 124298752 |
| 4 | 31470592 | 13854720 | 无 |
| 5 | 45325312 | 79366912 | 无 |

`/dev/klstage` 只映射所选布局的最后一个分区。原厂五分区时由 loop 挂载第五分区里的 Ubuntu 文件。三分区时为已有的第三分区根。[USB 安装器](installer.md)只接受原厂五分区作为安装起点。第三项经清盘确认后把第 3 至 5 分区合并为直接根分区，更新两份 GPT，第一、二项均不改 GPT。三分区仅允许检查。

## 只读检查

用 `lsblk -b -o NAME,TYPE,SIZE,LOG-SEC,TRAN,MOUNTPOINT` 核对整盘。在原厂系统或独立救援环境中运行。当前 Ubuntu 的 `/dev/klstage` 是分区视图，不能用作整盘输入。

~~~bash
sudo python3 -B tools/ufs_profile.py "${DISK:?set the verified whole disk path}"
~~~

FACTORY-LIKE 仅表示原厂布局匹配，安装前还须检查分区和引导条件。DIRECT 表示根几何匹配。STOP 时请查明原因。`--emit` 仅保留给 v0.1.1 的旧源码，不适用于新模块。

## 构建和验证

~~~bash
make ufs
make test
tests/vm-ufs /path/to/Image /path/to/arm64-static-busybox drivers/ufs/kl_ufs_guest.ko
tests/vm-loop /path/to/Image /path/to/arm64-static-busybox drivers/ufs/kl_ufs_guest.ko
~~~

使用相同 ABI 的配套内核输出。模拟测试需要支持 UFS 的 QEMU、fakeroot、e2fsprogs 及支持稀疏文件的本地文件系统。`kl_ufs_guest.ko` 仅绑定 QEMU 虚拟控制器。两种布局各验证错误身份拒绝、首次写入、第二次启动回读。loop 测试复用实际挂载和切根逻辑，跳过显示和外设初始化。

运行参数由 `tools/ufs_profile.py` 的 `from_path(..., runtime=True)` 本地生成。46 字节小端结构包含版本、分区号、主表头 CRC、备表头 CRC、分区数组 CRC、磁盘 GUID 原始字节和 ext4 UUID。内核要求 `accept_data=1` 且 `profile` 完全匹配。CRC 和 ID 校验用于防止选错盘，无法认证恶意篡改的介质。不要公开已安装机器的 GRUB 参数、原始磁盘或本地标识。
