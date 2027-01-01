# 接线、识别与刷机

**只想用电脑控光？** [网页首刷新板](https://jie-gongyuanqian.github.io/Godox-Square-Remote/) · [安装面板](easy.md)。仅支持 4 MB 的无屏 SuperMini。网页预置 CH01、ID 关闭。只有检查完整片并确认为空后，才会出现空板的二次勾选和「确认刷入」。识别到相同 USB 应用或已知 Square Light 标识会停止。带出厂点灯程序的新板只有勾选确认并点「清空并刷入」才会清空整片 Flash。网页不自动备份，旧程序或数据需要保留时请取消，先看下方备份说明。

## 硬件选型与买板避坑

本项目直接复用 **ESP32-S3** 芯片自带的 2.4GHz 射频发射神牛无线信号，**不需要额外购买任何外置射频模块**，以下两套推荐方案均**无需焊接**。

| 方案 | 推荐硬件 | 核心配置 | 适用场景与复刻建议 |
|---|---|---|---|
| **桌面 USB 版（最推荐入门）** | **ESP32-S3 SuperMini N4R2** | 4MB Flash（固件关闭 PSRAM） | 适合室内棚拍，USB 插 Mac 配合 `Square Light` 悬浮窗或 AI Agent 控灯。十几块钱，直接刷 `headless` 固件即用。 |
| **独立方屏版（外拍主力）** | **微雪 ESP32-S3-Touch-AMOLED-2.16** | 16MB Flash / 8MB PSRAM、480×480 触屏、三实体键、带电池接口 | 适合带出门脱机盲操、切预设和 `SOLO` 独亮，回屋插上 USB 也能当桌面发射棒。认准同款一体板，直接刷 `source` 固件。 |
| **裸板 + 第三方外接屏** | 普通 ESP32-S3 + 散装屏幕 | 驱动 IC / 引脚 / 分辨率各不相同 | **不推荐新手购买。** 无法直接刷入本仓库的触屏固件，必须自行修改屏幕驱动、触摸引脚和 UI 布局代码。 |

### 买板与接线 3 个避坑点

1. **认准 ESP32-S3，别买成 ESP32-C3**
   SuperMini 裸板市面上同时有 C3 和 S3 两个版本，外观几乎一模一样。本项目射频驱动基于 **ESP32-S3** 验证，网页不支持 ESP32-C3，下单前务必核对主控型号。
2. **SuperMini 遇 C-to-C 线不通电属常见现象**
   部分低价 SuperMini 裸板省掉了 USB-C 口的 5.1kΩ 识别电阻，用双头 C-to-C 线直连 MacBook 可能完全没反应。遇到这种情况，换一根 **USB-A 转 USB-C 数据线**（通过扩展坞或转接头连接）即可解决。
3. **电脑旁建议配短 USB 延长线**
   Mac 金属机身和高速 USB 扩展坞在 2.4GHz 频段有一定底噪。SuperMini 陶瓷天线体积小，建议配一根 30–50cm 的短 USB 延长线把板子引到桌边，无线信号会稳得多。

[主页](../README.md) · [构建源码](build.md) · [方屏操作图](guide.md) · [Windows 与命令行](cli.md)

## 怎么连接

| 用途 | 接法 |
|---|---|
| 户外调光 | 方屏靠电池供电，灯设为无线电 RX，匹配 CH、ID 和组别 |
| 电脑调光 | Mac 用数据线接一块控制器的原生 USB-C 口，打开 Square Light |
| 联机拍摄 | 550D 用 Mini USB 数据线接电脑的另一接口，X5C 单独留在热靴 |
| 拍照同步 | 相机和热靴引闪器配合，两盏 RX 灯指向静物。调功和曝光同步是两条路径 |

方屏与 SuperMini 二选一。不要把开发板接到相机 USB 口。灯身组别在灯上设置。只改面板上的频道不会替其他设备换频道。

## 核对板型

使用 ESP-IDF 配套的 esptool 5。先从菜单栏退出 Square Light 释放 USB，关闭串口监视器。列出设备，按插拔前后的差异识别目标。下面的 `PORT` 应替换为本次的端口。读芯片信息可能引起复位，但不写 Flash。

```sh
python -m serial.tools.list_ports -v
python -m esptool --port "$PORT" --connect-attempts 1 flash-id
```

请对照上方选型表，同时核实实物、芯片和 Flash 容量。下载单文件镜像时还要核对文件名前缀。

- **方屏**用 `Touch-16MB`，板载 8 MB 八线 PSRAM。
- **SuperMini** 用 `SuperMini-4MB`，板载 2 MB PSRAM，固件不启用。

USB 标识 `303A:1001` 在两种设备上都可能出现。仅凭此标识、端口名、Flash 容量或芯片型号不足以认定板型。ESP32-C3、圆屏和其他屏幕版本请勿使用这些镜像。检测结果不符时停止写入。

## 下载镜像

> **先看附件格式。** [v24.1](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1) 中的 `Square-V24.1-2.16.zip` 仅供微雪 2.16 英寸方屏使用。解压后请按包内 README 的分段镜像说明操作。以下单文件镜像表不适用于该 ZIP。SuperMini 可按[无屏版构建说明](../headless/README.md)从源码构建。

仅适用于含下列文件的[版本包](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases)。先核对 SHA256SUMS。已有程序或重要设置请先备份到仓库以外的位置。单独导出 JSON 只能恢复控光配置。

| 文件后缀 | 写入起点 | 什么时候选 |
|---|---|---|
| `-factory-0x0.bin` | `0x0` | 空白板或明确要重新初始化的设备。包含引导程序、分区表、应用及填充区，**会覆盖 NVS** |
| `-app-0x10000.bin` | `0x10000` | 已装同板型、相同分区和兼容引导程序的升级。保留原 NVS |

每次只选一个文件。不能把 app 镜像写在 0 地址，也不要把两块板的镜像混用。以下为 macOS 命令示例，`PORT`、`IMAGE`、`OFFSET`、`SIZE` 和 `BACKUP` 均需先赋值。SIZE 按实测容量设为 `0x400000`（4 MB）或 `0x1000000`（16 MB）。备份使用新文件名。

```sh
# 在包含全部下载文件的目录校验
shasum -a 256 -c SHA256SUMS
# 读出原板完整 Flash，保护好备份
python -m esptool --chip esp32s3 --port "$PORT" read-flash 0 "$SIZE" "$BACKUP"
# 重新核对端口、板型、文件和偏移后再执行
python -m esptool --chip esp32s3 --port "$PORT" --connect-attempts 1 write-flash "$OFFSET" "$IMAGE"
python -m esptool --chip esp32s3 --port "$PORT" --connect-attempts 1 verify-flash "$OFFSET" "$IMAGE"
```

手工写入前确认设备未启用与镜像不兼容的安全启动或 Flash 加密。不要强制绕过 esptool 的保护。SuperMini 也可使用[源码版脚本](../headless/README.md)，它按分段写入，保留 NVS。

## USB 复位排查

- 无端口先核对数据线、原生 USB 接口和系统设备列表。端口被占用时先退出对应程序。
- 需要手动下载模式时，按住标为 BOOT 的键，点按 RST / RESET 后松开 BOOT。没有复位键时，按住 BOOT 接回 USB 再松开。方屏 BOOT 可能兼作减号键，按实物标识操作。
- 写入已验证但复位失败时，松开 BOOT，再按 RESET 或重新上电。不要直接重复烧录。重新枚举后端口名可能变化。
- 运行 `python tools/remote.py state`。应收到 `ok=1`、`cfg.v=24`、`frames=0`。再核对实际频道、无线 ID 和组别。验收查询不会试闪。

更多命令见 [Espressif esptool 文档](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/esptool/basic-commands.html)。
