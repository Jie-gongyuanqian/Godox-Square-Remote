# Godox Square Remote

用一块十几块钱的 **ESP32-S3 SuperMini**，就能无线调神牛离机闪光灯的 M 档功率。板子直接发射 2.4 GHz 信号，无需外接发射模块。

它只管调参数和试闪。按快门时，仍由相机热靴上的引闪器（比如 X5C）同步引闪。灯不会回传数据，实际功率以灯屏为准。

## 三种玩法，按手头的设备选

| 玩法 | 买什么硬件 | 刷哪套固件 | 怎么控制 | 使用门槛 |
| --- | --- | --- | --- | --- |
| **1. 手机 + 手表蓝牙控**（V25 Beta） | ESP32-S3 SuperMini N4R2 | [蓝牙实验固件](firmware/supermini-ble-v1/) | [iPhone 配对和配置，Apple Watch 切预设、微调功率](mobile/) | **需 Mac + Xcode 自签**。免费个人团队的[描述文件有效期为 7 天](https://developer.apple.com/help/account/basics/about-your-developer-account)，到期后需重新构建并安装 |
| **2. Mac 桌面棚拍**（稳定版） | ESP32-S3 SuperMini N4R2 | [USB 正式固件](headless/) | [Square Light 悬浮窗](docs/macos.md) 或 [命令行](docs/cli.md) | **免自签**。刷好固件、装好面板后，用 USB 数据线接 Mac |
| **3. 独立方屏外拍**（稳定版） | 微雪 2.16 英寸 AMOLED 触屏一体板 | [方屏正式固件](source/) | [触屏 + 3 颗实体键](docs/touch.md)，也能接 Mac | **免自签**。同款一体板刷好后可脱机使用 |

> **动手前看这 4 条**
>
> - 玩法 2、3 用稳定版 **[V24.1](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1)**。该发布页只附带微雪方屏固件，USB 版和 Mac 面板需[从源码构建](docs/AGENT_INSTALL.md#usb)。**[V25 Beta](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v25-beta)** 只放源码，没有现成安装包和 3D 打印件。
> - 同一块 SuperMini，玩法 1 的 USB 只供电，玩法 2 的 USB 传数据。两套固件不同，切换前先备份。
> - 蓝牙固件目前只验证过已有兼容引导程序和分区的板子升级。**全新空白板全量首刷还没单独验证。**
> - 仅支持 M 手动档，不支持 TTL 自动测光，不控制相机快门。

## 给 AI Agent 的快速入口

让 Codex、Claude Code 等 Agent 帮你部署时，先让它读 [`docs/AGENT_INSTALL.md`](docs/AGENT_INSTALL.md)，告诉它板子型号和玩法编号。

- [`source/`](source/) · 微雪 2.16 英寸方屏正式固件（玩法 3）
- [`headless/`](headless/) · SuperMini USB 正式固件（玩法 2）
- [`macOS/`](macOS/) · Apple Silicon Mac 桌面悬浮窗，需 macOS 14+（玩法 2、3）
- [`firmware/supermini-ble-v1/`](firmware/supermini-ble-v1/) · SuperMini 蓝牙实验固件，见 [SquareV1 协议](docs/ble-protocol.md)（玩法 1）
- [`mobile/`](mobile/) · 原生 iOS 17+ / watchOS 10+ 工程，无第三方依赖（玩法 1）

## 买板避坑

- **SuperMini 认准 ESP32-S3 N4R2（4 MB Flash），别买 C3。** 两款外观相似，购买前核对芯片型号。
- **方屏认准微雪 ESP32-S3-Touch-AMOLED-2.16**（16 MB Flash / 8 MB PSRAM）。普通裸板外接其他屏幕时，驱动和引脚可能不同，无法直接套用本项目的方屏固件。详见[选板与接线](docs/hardware.md)。

## 功率模板表

| 模板 | 功率范围 | 最细步进 | 说明 |
| --- | --- | --- | --- |
| **标准 L** | 1/1 – 1/128 | 0.1 EV | 适合常规老款或入门灯 |
| **主流 S** | 1/1 – 1/256 | 0.1 EV | 已在 TT685 II 上逐档核对 |
| **超低 X** | 1/1 – 1/1024 | 1/3 EV | 需灯具支持，已在改版固件 iT32 上核对。HSS 下最低 1/16，退出后恢复原功率 |

## 实测设备与限制

- **方屏与桌面版**已用 Canon EOS 550D、神牛 X5C、改版 iT32（A 组）和 TT685 II（B 组）实拍。
- **蓝牙版**已验证中文预设名同步、手表直连和滑槽调功。松手后立即垂腕测过一次，A 组功率改变，B 组保持不变。手表伴侣自动安装尚未验证，可用 Xcode 单独安装。详见[真机验收记录](mobile/Verification.md)。
- **四组联调**中，C、D 组已用单灯换组验证，尚未同时接入四盏实灯。Windows 目前只提供命令行工具，COM 口识别仅做过模拟验证。

## 致谢与 GPLv3 协议

* 底层 2.4G 射频实现基于 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)，感谢原作者开源。
* 本项目为非官方 DIY 工具，包含控制器固件、桌面和移动应用，不提供任何相机或闪光灯的改版固件。
* 遵循上游要求，采用 **[GNU GPLv3](LICENSE)** 协议开源，第三方许可声明见 [licenses/](licenses/)。
