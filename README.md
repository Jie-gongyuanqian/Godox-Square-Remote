# Godox Square Remote

Square Light 用一块 ESP32-S3 SuperMini 无线调节神牛闪光灯的 M 档功率。电脑通过 USB 连接控光板，控光板直接向灯发送 2.4 GHz 设置。

## 小白 3 分钟上手

**[网页刷机](https://jie-gongyuanqian.github.io/Godox-Square-Remote/) · [Mac 安装包](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Mac-arm64.dmg) · [Windows 便携版](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Windows-x64.zip) · [3D 外壳与键帽](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-SuperMini-R11-STL.zip)**

准备一块 **ESP32-S3 SuperMini（4 MB Flash）** 和一根 USB 数据线。推荐 N4R2，固件不启用 PSRAM。**不支持 ESP32-C3，微雪方屏不要刷这个版本。** 无需 AI、开发环境或 Apple 开发者账号。

1. **刷板。** 已有 V24 USB 版直接跳到第 2 步。新板用电脑上的 Chrome 或 Edge 打开[刷机页](https://jie-gongyuanqian.github.io/Godox-Square-Remote/)，只插一块板，核对板型并选择串口。空板会显示「已确认整片为空」，再次勾选并点「确认刷入」。校验通过后关闭网页，拔插一次。新板若预装点灯程序（Blink），仅在确认数据可丢弃时勾选确认，点「清空并刷入」。**会清空整片 4 MB Flash**。用过 Square Light 或不确定来源时请取消，先[核对并备份](docs/hardware.md)。
2. **打开面板。** Mac 双击 DMG，把 Square Light 拖进 Applications，再从「应用程序」打开。Windows 先全部解压，再双击 `Start.cmd`，在本机浏览器点「连接并读取」。[首次打开帮助](docs/easy.md) · [校验清单](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/SHA256SUMS.txt)
3. **对齐灯的地址。** 网页首刷预设 **CH01、ID 关闭**。在灯上选无线电 RX，频道、ID 与面板一致，组别选 A 或 B。USB 版无需按 BOOT 配对。已有设置以面板显示为准。调功后看灯屏确认。

可选的 [R11 外壳](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-SuperMini-R11-STL.zip) 适合 18 × 23.5 mm、未焊排针的裸板，含 STL、S/M/L 键帽和装配图。裸板可以直接使用。

> **版本怎么选？** 本页入口只刷 [V24.1 稳定版 USB 固件](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1-easy.1)。Mac 支持 Apple 芯片、macOS 14 起。Windows 10/11 x64 面板为预览版。网页首刷和 Windows 控光已经过模拟测试，尚待真机验收。
>
> 想用手机或手表，请看 [V25 蓝牙 Beta](docs/AGENT_INSTALL.md#ble)，需要单独的固件和 Xcode 自签。**iPhone 拍摄引闪实验没有打进本次发布包。** 控光板只管手动参数和试闪，按快门时仍需热靴引闪器同步，不支持 TTL。

## 三种玩法，按手头的设备选

| 玩法 | 买什么硬件 | 刷哪套固件 | 怎么控制 | 使用门槛 |
| --- | --- | --- | --- | --- |
| **1. 手机 + 手表蓝牙控**（V25 Beta） | ESP32-S3 SuperMini N4R2 | [蓝牙实验固件](firmware/supermini-ble-v1/) | [iPhone 配对和配置，Apple Watch 切预设、微调功率](mobile/) | **需 Mac + Xcode 自签**。免费个人团队的[描述文件有效期为 7 天](https://developer.apple.com/help/account/basics/about-your-developer-account)，到期后需重新构建并安装 |
| **2. 电脑 USB 控光**（稳定固件） | ESP32-S3 SuperMini N4R2 | [USB 正式固件](headless/) | [Mac 悬浮窗](docs/macos.md) 或 [Windows 预览面板](docs/easy.md) | **免自签**。刷好固件后，用 USB 数据线接电脑 |
| **3. 独立方屏外拍**（稳定版） | 微雪 2.16 英寸 AMOLED 触屏一体板 | [方屏正式固件](source/) | [触屏 + 3 颗实体键](docs/touch.md)，也能接 Mac | **免自签**。同款一体板刷好后可脱机使用 |

[方屏原版附件](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1) 仅适配微雪 2.16 英寸，不能给 SuperMini 用。蓝牙路线的 USB 仅供电，首次全刷尚未单独验证。切换固件前务必备份。

## 进阶安装和源码

[发布包制作与离线检查](tools/easy/README.md) · 需要 Agent 协助时，先让它读 [`docs/AGENT_INSTALL.md`](docs/AGENT_INSTALL.md)，告诉它板子型号和玩法编号。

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
- **四组联调**中，C、D 组已用单灯换组验证，尚未同时接入四盏实灯。Windows 面板复用[命令行工具](docs/cli.md)，COM 口识别和收发只做过模拟验证。

## 致谢与 GPLv3 协议

* 底层 2.4G 射频实现基于 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)，感谢原作者开源。
* 本项目为非官方 DIY 工具，包含控制器固件、桌面和移动应用，不提供任何相机或闪光灯的改版固件。
* 遵循上游要求，采用 **[GNU GPLv3](LICENSE)** 协议开源，第三方声明见 [licenses/](licenses/) 和 [网页依赖许可](docs/flash/vendor/LICENSES.txt)。
