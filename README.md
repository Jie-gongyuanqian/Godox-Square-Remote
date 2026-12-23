# Godox Square Remote

用一块 **ESP32-S3** 无线控制神牛离机闪光灯（M 手动模式），**不需要外接任何射频模块**。

做这个项目的起因很简单：手头一台老佳能 550D 配了两盏神牛灯（iT32 + TT685 II），拍模型时每次调光比都要在电脑和灯架之间来回跑，干脆自己做了两套方案：

1. **带屏独立版（外拍用）**：用微雪 2.16 寸方屏一体板，自带电池和按键，不带电脑也能独立调功、切预设、点 SOLO 单看一盏灯。
2. **无屏桌面版（棚拍用）**：如果你不想买方屏，直接买一块十几块钱的 **ESP32-S3 裸板**（SuperMini）插在 Mac 上，用配套的 **Square Light** 悬浮窗就能控灯。
3. **支持 AI Agent 控灯**：Mac 面板和底层命令行（`remote.py`）共用同一套控制接口，可以让 Codex、Claude 等 AI Agent 直接调用来改功率、试闪或跑布光脚本。

[选板与复刻](#想复刻需要买什么) · [上手步骤](#怎么用) · [方屏说明](docs/touch.md) · [Mac 面板](docs/macos.md) · [命令行与脚本](docs/cli.md) · [给 AI Agent 看的刷机指南](AGENTS.md) · [固件下载](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases)

![方屏、USB 发射棒、Mac 与两盏离机闪光灯的概念效果图](preview/hero.png)

*封面为概念图，下面放的是实机界面。*

---

## 想复刻需要买什么？

两种方案共用一套神牛 2.4G 协议，按你的使用场景二选一就行，**都不需要焊接**：

| 方案 | 推荐购买的硬件 | 怎么玩 | 复刻难度 |
|---|---|---|---|
| **桌面 USB 版** | **ESP32-S3 SuperMini N4R2**（4MB Flash） | USB 插 Mac，用 `Square Light` 悬浮窗或 Python / AI 控灯 | 极低（十几块钱，最推荐先试这个） |
| **独立方屏版** | **微雪 ESP32-S3-Touch-AMOLED-2.16**（16MB Flash / 8MB PSRAM） | 自带 480×480 触屏、三颗实体键和电池，可脱机外拍，也能插 Mac 当发射棒 | 低（买同款一体板直接刷） |

> **买板避坑**：如果你想直接刷本仓库的触屏固件，请认准同款微雪 2.16 寸一体板。自己拿普通 ESP32 裸板接其他型号的外接屏，因为屏幕驱动 IC 和引脚不同，没法直接刷，需要自己移植显示和触摸驱动。

详细接线、串口和编译步骤见 [选板与安装](docs/hardware.md) 和 [构建与验证指南](docs/build.md)。如果是让 AI Agent 帮你自动识别板子并刷机，直接把仓库丢给它看 [AGENTS.md](AGENTS.md) 即可。

---

## 界面与核心功能

![方屏主屏、四格预设及 Mac 控光窗口](preview/interfaces.png)

*左、中为方屏主屏与预设界面，右为 Mac 悬浮窗 [Square Light](preview/SquareLight.png)（支持 Apple Silicon，macOS 14+）。方屏图文长图可在 [这里](docs/guide.md) 查看。*

两种硬件都支持 **A / B / C / D 四组** 控制、**M 手动功率调节**、单组试闪、四套预设（短按调用、长按保存）、**ALL** 全组联调、**SOLO** 单组独亮、**SYNC** 一键重发，以及 **HSS** 高速同步状态保护和 JSON 配置备份。

### 支持的功率档位模板

| 模板 | 功率范围 | 最细步进 | 说明 |
|---|---|---|---|
| **标准 L** | 1/1 – 1/128 | 0.1 EV | 适配常规神牛老款/入门灯 |
| **主流 S** | 1/1 – 1/256 | 0.1 EV | 已在 TT685 II 上逐档核对 |
| **超低 X** | 1/1 – 1/1024 | 1/3 EV | 需灯具自身支持（已在改版固件 iT32 上核对；HSS 下最低 1/16，退出自动恢复原功率） |

---

## 怎么用

![两种模式下调功与同步的分工示意](preview/modes.png)

**核心逻辑：ESP32 只管无线调参数和试闪，按下快门时的同步引闪依然交给相机机顶的引闪器（比如神牛 X5C）。**

1. 把闪光灯切到无线电 **RX**、**M 手动档**，将灯、机顶引闪器和 ESP32 设成相同的频道（CH）和 ID。
2. 选好对应灯具的功率模板（新板默认：`source/` 方屏为 CH01 / ID 关闭，`headless/` 裸板为 CH10 / ID07），点一下 **SYNC** 把参数同步过去。
3. 棚拍时，相机和 ESP32 各用一根 USB 线接 Mac（比如我用 550D + RapidRAW 看图，旁边浮着 Square Light 滚轮调灯）。只调灯时不接相机也能用。
4. 想用脚本或 AI Agent 控制时，直接走 [命令行工具](docs/cli.md) 或连接 Square Light 的本地接口，支持状态查询、调功、独亮和试闪。

---

## 实测设备与目前限制

这套方案已经在以下设备上跑通实拍：**Canon EOS 550D + 神牛 X5C（机顶同步）+ 改版 iT32（A 组轮廓光）+ TT685 II（B 组主光）**，完整源码分别在 [source/](source/)（方屏）和 [headless/](headless/)（SuperMini）。

几个客观限制提前说明，省得踩坑：

* **仅支持 M 手动档**：不支持 TTL 自动测光，也不负责相机快门控制。
* **单向广播、无状态回传**：神牛 2.4G 协议下接收灯不会回传数据，屏幕和 App 显示的是发出去的设定值，实际以灯屏为准；换电池或灯休眠唤醒后点一下 **SYNC** 即可。
* **系统与实测范围**：`Square Light` 目前只有 macOS（Apple Silicon）版，Windows 暂只有命令行工具（且 COM 口为模拟验证）；四盏实灯同时联调尚未凑齐验证，C/D 组是通过单灯换组测通的。
* **发布包说明**：[v24.1 Release](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1) 目前直接附带了微雪方屏固件，SuperMini 与 Square Light 可按 [构建指南](docs/build.md) 从主分支编译。

---

## 致谢与协议

* 底层 2.4G 射频实现基于 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)，感谢原作者开源。
* 本项目为非官方 DIY 工具，仅包含控制器固件与桌面端软件，不提供任何相机或闪光灯的改版固件。
* 遵循上游要求，采用 **[GNU GPLv3](LICENSE)** 协议开源，第三方许可声明见 [licenses/](licenses/)。
