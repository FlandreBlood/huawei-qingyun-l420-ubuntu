# Hi1105 Wi-Fi / Bluetooth on the L420

`kl_peer` 是面向 L420 的实验性 FullMAC 站点驱动。参考机在 Linux 6.18 上使用 cfg80211、wpa_supplicant 和 NetworkManager，桌面右上角可以选网。蓝牙通过 [kl_tcu_cycle](../bluetooth) 与同一颗组合芯片通信。

## 部件与依赖

| 模块 | 角色 | 直接依赖 |
|---|---|---|
| `l420_kport` | PCIe Kport 平台支持 | 参考机的 PCIe、时钟和 SMMU 配置 |
| `kl_tcu_cycle` | RC1、共享资源和蓝牙 HCI 传输 | bluetooth、l420_kport |
| `kl_peer` | Wi-Fi 关联、收发和网络接口 | cfg80211、kl_tcu_cycle、l420_kport |

这套模块依赖 L420 的板载 PCIe 和组合芯片。可以直接使用[预编译包](../../docs/prebuilt.md)。选择自行编译时，用项目根目录的 `make kernel` 和 `make` 完成构建。可通过以下命令核对产物，不需要加载模块。

~~~sh
modinfo -F depends drivers/wifi/kl_peer.ko
modinfo -F depends drivers/bluetooth/kl_tcu_cycle.ko
modinfo -F vermagic drivers/wifi/kl_peer.ko
tools/check-firmware /vendor
~~~

## 固件和板级配置

[firmware.sha256](firmware.sha256) 列出 Wi-Fi、蓝牙和通用 INI 的六项摘要。用目标机自身匹配版本的文件核对，保持目录层次。若有不符，先检查固件代际、载荷长度和协议差异。直接替换摘要会失去版本检查的意义。

运行时需要目标机自己的无线地址及校准信息。当前代码在 `/run/lab12/klvv-nv/` 读取 `MACWLAN.bin`、`MACBT.bin` 和 `pa605`。这些文件和供应商固件未收录，不能在不同电脑之间复用。仓库的 `abi`、`nvabi` 和 `boardcn.h` 对应通用配置格式和地区参数，不能代替逐机校准。

参考机先建立板级电源、时钟和 GPIO，再接管 RC1、完成蓝牙固件初始化并由 Wi-Fi 驱动借用资源。完整启动顺序由设备专用的引导环境管理。依赖列表无法描述电源时序，禁止直接批量加载、热卸载或循环复位这些模块。

## 运行范围

- 以中国大陆配置验证 STA、WPA2-PSK/CCMP，未验证 WPA3、企业认证、热点或其他监管域。
- 测过 2.4 GHz 以及 5 GHz，包括信道 149。特定信道的 VHT 路径不代表任意 AP、频宽或速率均受支持。
- `worker.h` 校验本机参数，`portdev.h` 对接 cfg80211，`rx_budget.h` 控制接收处理，`vht149.h` 记录 VHT 限制。
- `make test` 运行本地收发、队列和协议逻辑测试。它不发射无线信号，不能替代关联和共存实测。

## 在已经适配的机器上检查

~~~sh
tools/status
nmcli -t -f DEVICE,TYPE,STATE device
iw dev klscan0 link | grep -E 'freq|signal|bitrate|Not connected'
~~~

先核对接口是否出现，再分别检查关联、DHCP 地址和默认路由。排查 Mesh 时两台机器需要连接同一频段的同一节点，并在相近位置同步测试到网关的丢包。对外反馈只需注明频段、信道、信号强度、样本量和丢包数。

## 准备通用查找表

预编译包已包含 `kl-matrix.bin`，无需编译或取得旧模块。源码用户在仓库根目录运行以下命令即可生成同一文件，只需要 Python 3 标准库。

~~~sh
mkdir -p -m 700 private
tools/build-matrix private/kl-matrix.bin
~~~

工具读取 GPL 源码中的 [23 张通用表](coefficients.txt)，按 [matrix.tsv](matrix.tsv) 检查每张表的尺寸和 SHA-256。重建后的 39,632 字节与参考实现一致。来源、修改记录和重新提取命令见 [NOTICE.md](../../NOTICE.md)。旧工具 `tools/pack-matrix` 仍可用于比对匹配的未剥离 ARM64 模块。

在目标机匹配的启动环境中，驱动从 `/vendor/firmware/hi1105/pilot/kl-matrix.bin` 读取表。`check-firmware` 检查其余六项输入。表文件由驱动单独校验。逐机射频校准和无线地址仍由原设备提供。参考机原型使用内嵌通用表，新的文件路径还需要真机验证。
