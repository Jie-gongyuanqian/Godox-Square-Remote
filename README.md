# Godox Square Remote

用一块 **ESP32-S3** 调整神牛离机闪光灯的 M 档功率，板子直接发射 2.4 GHz 信号，无需外接射频模块。拍摄时仍由机顶引闪器同步快门。

## 先选一条路线

| 路线 | 手头的硬件 | 固件与控制端 | 第一步 |
| --- | --- | --- | --- |
| **1 · iPhone + Apple Watch** · V25 Beta | ESP32-S3 SuperMini N4R2 | [BLE 1.1 实验固件](firmware/supermini-ble-v1/) + [移动端](mobile/) | [用 Xcode 自签](docs/AGENT_INSTALL.md#ble)，手机配对后，手机或手表可单独直连 |
| **2 · Mac 桌面棚拍** · 免自签 | ESP32-S3 SuperMini N4R2 | [USB 正式固件](headless/) + [Square Light](macOS/source/) | [用 USB 数据线接 Mac](docs/AGENT_INSTALL.md#usb)，从悬浮窗调光 |
| **3 · 方屏脱机外拍** · 免自签 | 微雪 ESP32-S3-Touch-AMOLED-2.16 | [方屏正式固件](source/) | [用触屏和实体键操作](docs/AGENT_INSTALL.md#screen)，也可接 Mac |

同一块 SuperMini 有两种固件。选路线 1 时 USB 只供电，选路线 2 时 USB 传数据。已经能用的设备先核对当前固件，切换路线前先备份。**路线 1 的烧录说明限已有兼容分区的板子，空白板首次全量烧录尚未单独验证。**

[用户与 AI Agent 安装指南](docs/AGENT_INSTALL.md) · [选板与复刻](#想复刻需要买什么) · [上手步骤](#怎么用) · [方屏说明](docs/touch.md) · [Mac 面板](docs/macos.md) · [USB 命令行](docs/cli.md) · [版本下载](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases)

## V25 Beta · 抬腕切场景

在 iPhone 上配置灯组、频道、ID 和 HSS，给 P1–P4 起名并保存场景。点「释放给手表」后，Apple Watch 直接连接板子。表冠只翻页，第一页切预设，第二页滑动微调，第三页提供 SOLO、试闪、SYNC 和断开连接。

<p>
  <img src="mobile/screenshots/06-presets-46.png" width="155" alt="手表首页的四套预设">
  <img src="mobile/screenshots/07-slider-46.png" width="155" alt="手表选组和功率滑槽">
  <img src="mobile/screenshots/08-tools-46.png" width="155" alt="手表工具页">
</p>

[手机和手表操作说明](mobile/README.md) · [双灯实测记录](mobile/Verification.md) · [SquareV1 蓝牙协议](docs/ble-protocol.md)

本次提供手动安装步骤。跨账号自动选择 Team、派生 Bundle ID 和一键装机脚本计划在 V25.1 验证。路线 2、3 沿用 V24.1，无需安装移动端。

## 方屏和桌面版

最早拍模型用的是一台佳能 550D 和两盏神牛灯（iT32 + TT685 II）。为了少在电脑和灯架之间来回跑，做了外拍用的独立方屏和棚拍用的 Mac 悬浮窗。Mac 面板和命令行工具共用控制接口，也可以让 AI Agent 查询状态或运行布光脚本。

![方屏、USB 发射棒、Mac 与两盏离机闪光灯的概念效果图](preview/hero.png)

*封面为概念图，下面放的是实机界面。*

---

## 想复刻需要买什么？

两款硬件都不需要焊接。SuperMini N4R2 可选路线 1 或 2，微雪一体板对应路线 3。

| 方案 | 推荐购买的硬件 | 怎么玩 | 复刻难度 |
|---|---|---|---|
| **桌面 USB 版** | **ESP32-S3 SuperMini N4R2**（4MB Flash） | USB 插 Mac，用 `Square Light` 悬浮窗或 Python / AI 控灯 | 极低（十几块钱，最推荐先试这个） |
| **独立方屏版** | **微雪 ESP32-S3-Touch-AMOLED-2.16**（16MB Flash / 8MB PSRAM） | 自带 480×480 触屏、三颗实体键和电池，可脱机外拍，也能插 Mac 当发射棒 | 低（买同款一体板直接刷） |

> **买板避坑**：如果你想直接刷本仓库的触屏固件，请认准同款微雪 2.16 寸一体板。自己拿普通 ESP32 裸板接其他型号的外接屏，因为屏幕驱动 IC 和引脚不同，没法直接刷，需要自己移植显示和触摸驱动。

路线 2、3 的接线、串口和编译步骤见 [选板与安装](docs/hardware.md) 和 [构建与验证指南](docs/build.md)。路线 1 请看 [BLE 固件说明](firmware/supermini-ble-v1/README.md)。

---

## 界面与核心功能

![方屏主屏、四格预设及 Mac 控光窗口](preview/interfaces.png)

*左、中为方屏主屏与预设界面，右为 Mac 悬浮窗 [Square Light](preview/SquareLight.png)（支持 Apple Silicon，macOS 14+）。方屏图文长图可在 [这里](docs/guide.md) 查看。*

方屏与 USB 桌面版支持 **A / B / C / D 四组** 控制、**M 手动功率调节**、单组试闪、四套预设（短按调用、长按保存）、**ALL** 全组联调、**SOLO** 单组独亮、**SYNC** 一键重发，以及 **HSS** 高速同步状态保护和 JSON 配置备份。

### 支持的功率档位模板

| 模板 | 功率范围 | 最细步进 | 说明 |
|---|---|---|---|
| **标准 L** | 1/1 – 1/128 | 0.1 EV | 适配常规神牛老款/入门灯 |
| **主流 S** | 1/1 – 1/256 | 0.1 EV | 已在 TT685 II 上逐档核对 |
| **超低 X** | 1/1 – 1/1024 | 1/3 EV | 需灯具自身支持（已在改版固件 iT32 上核对。HSS 下最低 1/16，退出自动恢复原功率） |

---

## 怎么用

![方屏和桌面模式下调功与同步的分工示意](preview/modes.png)

**核心逻辑：ESP32 只管无线调参数和试闪，按下快门时的同步引闪依然交给相机机顶的引闪器（比如神牛 X5C）。**

1. 把闪光灯切到无线电 **RX**、**M 手动档**，将灯、机顶引闪器和 ESP32 设成相同的频道（CH）和 ID。
2. 先看设备当前地址。无已存配置时，蓝牙版默认 CH11 / ID07，USB 版默认 CH10 / ID07，方屏默认 CH01 / ID 关闭。核对功率模板并确认同地址只有目标灯，再点 **SYNC** 重发设置。
3. 蓝牙版由手机或手表轮流直连。用 Mac 棚拍时，相机和 ESP32 各用一根 USB 线接 Mac（比如我用 550D + RapidRAW 看图，旁边浮着 Square Light 滚轮调灯）。只调灯时不接相机也能用。
4. 路线 2、3 接入 USB 后，想用脚本或 AI Agent 控制时，直接走 [命令行工具](docs/cli.md) 或连接 Square Light 的本地接口，支持状态查询、调功、独亮和试闪。

---

## 实测设备与目前限制

方屏与桌面版的实拍组合为 **Canon EOS 550D + 神牛 X5C（机顶同步）+ 改版 iT32（A 组轮廓光）+ TT685 II（B 组主光）**，完整源码分别在 [source/](source/)（方屏）和 [headless/](headless/)（SuperMini）。

几个客观限制提前说明，省得踩坑：

* **仅支持 M 手动档**：不支持 TTL 自动测光，也不负责相机快门控制。
* **单向广播、无状态回传**：神牛 2.4G 协议下接收灯不会回传数据，屏幕和 App 显示的是发出去的设定值，实际以灯屏为准。换电池或灯休眠唤醒后点一下 **SYNC** 即可。
* **系统与实测范围**：桌面端 `Square Light` 适用于 Apple Silicon Mac，移动端要求 iOS 17+、watchOS 10+，Windows 暂只有命令行工具（且 COM 口为模拟验证）。四盏实灯同时联调尚未凑齐验证，C/D 组是通过单灯换组测通的。
* **发布包说明**：[v24.1 Release](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1) 目前直接附带了微雪方屏固件，SuperMini 与 Square Light 可按 [构建指南](docs/build.md) 从主分支编译。

---

## 致谢与协议

* 底层 2.4G 射频实现基于 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)，感谢原作者开源。
* 本项目为非官方 DIY 工具，包含控制器固件、桌面和移动应用，不提供任何相机或闪光灯的改版固件。
* 遵循上游要求，采用 **[GNU GPLv3](LICENSE)** 协议开源，第三方许可声明见 [licenses/](licenses/)。
