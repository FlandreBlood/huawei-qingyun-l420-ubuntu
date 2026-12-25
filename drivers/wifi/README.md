# Hi1105 Wi-Fi / Bluetooth on the L420

`kl_peer` 是面向 L420 的实验性 FullMAC 站点驱动。参考机在 Linux 6.18 上使用 cfg80211、wpa_supplicant 和 NetworkManager，桌面右上角可以选网。蓝牙通过 [kl_tcu_cycle](../bluetooth) 与同一颗组合芯片通信。

## 部件与依赖

| 模块 | 角色 | 直接依赖 |
|---|---|---|
| `l420_kport` | PCIe Kport 平台支持 | 参考机的 PCIe、时钟和 SMMU 配置 |
| `kl_tcu_cycle` | RC1、共享资源和蓝牙 HCI 传输 | bluetooth、l420_kport |
| `kl_peer` | Wi-Fi 关联、收发和网络接口 | cfg80211、kl_tcu_cycle、l420_kport |

这套模块依赖 L420 的板载 PCIe 和组合芯片。先用项目根目录的 `make kernel` 和 `make` 完成构建。可通过以下命令核对产物，不需要加载模块。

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

公开版将 23 张 Hi1105 通用表改为运行时读取。需要一个来源可信、符号表完整、与 [matrix.tsv](matrix.tsv) 中各表 SHA-256 均匹配的 AArch64 目标模块。该步骤仅读取指定 ELF 数据，不执行或加载输入模块。不能用另一个型号的模块或逐机校准文件替代。没有匹配模块时，仍可构建和运行逻辑测试，无法完成公开版无线初始化。

~~~sh
# 在仓库根目录，使用带 pyelftools 的 Python 3
sudo apt install python3-pyelftools
mkdir -p -m 700 private
/usr/bin/python3 tools/pack-matrix "${WIFI_MODULE:?set path to matching unstripped module}" private/kl-matrix.bin
~~~

输出为 39632 字节。制作目标机自己的启动环境时，将它放入 `/vendor/firmware/hi1105/pilot/kl-matrix.bin`。不要将输出提交到 Git。驱动在使用前会核对长度与整体摘要。`check-firmware` 检查原有的六项输入，额外生成的表由驱动单独检查。

参考机原型使用内嵌通用表。公开版导出的表与原型数据逐字节一致，已验证编译和用户态帧测试，新的文件加载路径尚未在真机上验证。
