# Godox Square Remote

用一块 ESP32-S3 调节神牛离机闪光灯。外拍时在方屏上选组，棚拍时把方屏或 SuperMini 接到 Mac，在照片旁边直接调光。脚本和 AI Agent 也能使用同一套 V24 指令。

[选板与安装](docs/hardware.md) · [方屏操作](docs/touch.md) · [Square Light](docs/macos.md) · [命令行与 Windows](docs/cli.md) · [Agent 指南](AGENTS.md) · [版本与下载](https://github.com/he1228151152-glitch/Godox-Square-Remote/releases)

![方屏、USB 发射棒、Mac 与两盏离机闪光灯的概念效果图](preview/hero.png)

*封面为 AI 生成的外观示意。实际控制界面见下图。*

## 先选一种控制方式

| | 2.16 英寸方屏 | SuperMini USB 发射棒 |
|---|---|---|
| 适配硬件 | 微雪 ESP32-S3-Touch-AMOLED-2.16 | ESP32-S3 SuperMini N4R2 |
| 存储 | 16 MB Flash，8 MB PSRAM | 4 MB Flash，固件关闭 PSRAM |
| 独立操作 | 480 × 480 触屏、三颗按键、电池供电 | 需连接 USB 主机 |
| 电脑操作 | Square Light 或 Python，息屏仍可用 | Square Light 或 Python |
| 新板默认值 | CH01，ID 关闭，A/B 标准 | CH10，ID07，A 超低、B 主流 |
| 工程 | [source](source/) | [headless](headless/) |

两种固件均支持 **M 手动功率**、A–D 分组、单组试闪、全组联调、独亮、四套预设、HSS 设置和 JSON 配置备份。自动曝光、相机快门和照片传输由摄影设备与联机软件单独处理。

## 第一次控灯

1. 把灯切到无线电 RX。两灯示例用 A 组 iT32、B 组 TT685 II，先选普通同步。让控制器、灯和机顶引闪器使用相同的空闲频道与无线 ID。
2. 选择与灯具匹配的功率模板。初次试用先设 M 1/64，确认现场没有其他同地址的灯，再点 **SYNC**。此操作重发设置，不触发试闪。
3. 单独调 A 组一档，看 A 灯变化、B 灯保持原值，再调回。屏幕和串口显示控制器设定值，实际结果看灯屏。
4. 要拍照时，把兼容的引闪器装到相机热靴。仅调光时可以不接相机。

![两种模式下调功与同步的分工示意](preview/modes.png)

*架构图为 AI 示意。两种模式都由机顶引闪器负责快门同步。棚拍示例中，相机另接 Mac 使用 RapidRAW，Square Light 只连接控光板。*

## 操作界面

![方屏主屏、四格预设及 Mac 控光窗口](preview/interfaces.png)

[主屏](preview/field.png)和[预设](preview/field-presets.png)由方屏固件模拟器渲染，右侧为 [Mac 窗口截图](preview/SquareLight.png)。预设画面展示自定义示例，出厂布光见[方屏说明](docs/touch.md)。

| 控件 | 使用场景 |
|---|---|
| ALL | 一起调节所有显示且开启的组。到达边界的组单独停下，此后光比可能改变。 |
| SOLO | 临时只看一组的光效。退出时恢复原布光。 |
| P1–P4 | 短按调用、长按保存。预设保留当前频道、ID 和档位模板。 |
| SYNC | 灯具刚开机或疑似漏收时，重发当前开关、手动功率与 HSS。 |

### 普通同步下的功率模板

| 模板 | 范围 | 最细步进 | 适用条件 |
|---|---|---|---|
| 标准 L | 1/1 至 1/128 | 0.1 EV | 灯具自身支持相应档位 |
| 主流 S | 1/1 至 1/256 | 0.1 EV | 已在 TT685 II 上核对最低档 |
| 超低 X | 1/1 至 1/1024 | 1/3 EV | 已在支持扩展低功率的改版 iT32 上核对 |

切换模板不会改写灯具固件。超低模板在 HSS 下最低为 **1/16**，开启时功率可能明显升高。退出 HSS 会恢复开启前的快照。高速拍摄还要让相机和引闪器进入相应模式。

## 方屏图文指南

[在一页内阅读两张操作说明](docs/guide.md)。封面为概念图，CH10 / ID07 是搭配示例，实际地址以现场设备为准。

[产品封面](宣传图/01-四组闪光灯-一屏掌控.png) · [控光操作](宣传图/02-控光操作指南.png) · [功率与连接](宣传图/03-功率范围与连接.png) · [完整参数长图](宣传图/方屏遥控器-完整参数说明长图.png)

## 验证范围

- 方屏与 Mac 面板曾实测双灯调功、SOLO、单组试闪与恢复、HSS 进退。佳能 EOS 550D 搭配 X5C 的同步拍摄另做过验证。
- SuperMini 加 Mac 面板已在 RX A/B 两灯上验证 SYNC 和分别调功，最终均为 M 1/64。C、D 在前版通过同一盏接收灯换组验证，尚未完成四盏实体灯同时拍摄。
- 板端回执不代表灯具收到指令。射频实现具有实验性质。Windows 的 COM 串口选择已做模拟测试，实机连接待验证。没有 Windows 版 Square Light。
- 使用 [构建与验证指南](docs/build.md) 复现编译和离线测试。预编译包按版本放在 Releases，下载前请看对应板型和版本说明。

## 来源与许可

本项目为独立开发的非官方工具。射频部分基于 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)。保留 [GNU GPLv3 许可文本](LICENSE)、各源文件的许可标记和[第三方许可](licenses/)。本仓库提供控制器固件，不包含相机或闪光灯的改版固件。
