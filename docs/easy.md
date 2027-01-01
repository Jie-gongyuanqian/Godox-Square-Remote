# Square Light · 首次打开

[网页刷机](https://jie-gongyuanqian.github.io/Godox-Square-Remote/) · [安装包和附件](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/tag/v24.1-easy.1) · [SHA-256 清单](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/SHA256SUMS.txt) · [返回首页](../README.md)

## 先确认手里的板子

- **新买的 ESP32-S3 SuperMini** 用电脑 Chrome 或 Edge 进入网页。4 MB Flash、原生 USB 数据口，推荐 N4R2。它有 2 MB PSRAM，固件不使用。无 PSRAM 的同容量 S3 板只做过模拟，尚无实物兼容结论。C3、16 MB 方屏、其他型号都不要刷。
- **空板** 先勾选实物型号，选择串口。检查完全部 4 MB Flash 且确认为空后，页面才显示「已确认整片为空」。再次核对实物，勾选「我确认给这块空板刷入 USB 固件」，点击「确认刷入」。选择串口或只勾选都不会写入。
- **要停下来** 可在确认时或「复核中」点「取消」。90 秒未确认也会取消。断开后要重新选择和确认。已开始清空或写入就不要拔线。
- **带出厂点灯程序（Blink）的新板** 可能出现「板上已有程序或数据」。网页无法确认程序来源。确定可以丢弃全部数据后，勾选「我已核对板子，确认清空并覆盖」，再点「清空并刷入」。这会清空整片 4 MB Flash，旧程序、配置和配对信息都无法撤销。网页不自动备份。没有勾选或点「取消」不会清空。
- **已能 USB 控光** 就只装面板。希望继续用 iPhone 或手表控制时，请保留蓝牙版。仅蓝牙版首次配对才在板子启动后按 BOOT 约 2 秒，快闪就松手，30 秒内在手机配对。[蓝牙版操作](AGENT_INSTALL.md#ble)
- **从 V25 BLE 切换到 USB 或清空重刷** 只适用于已核对的 4 MB 无屏 ESP32-S3 SuperMini。本地网页识别到 Square Light 固件（包括相同 USB 应用）或历史配置时，会列出识别类型。确认已备份或无需保留后，分别勾选实物和清空确认，再点「清空并刷入」。90 秒内未完成确认和复核会自动取消。清空整片 4 MB Flash 会永久丢失原固件、频道、ID、预设和配对信息。复核整片为空后才刷入 V24.1 USB（CH01 / ID 关闭）。网页不自动备份。用过 Square Light 却未识别出来或不确定时，请取消并看[备份说明](hardware.md)。

## Mac · 拖进应用程序

1. 下载 [Apple 芯片 Mac 安装包](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Mac-arm64.dmg)。需 macOS 14 或更新版本。打开 DMG，把 Square Light 拖到 Applications，推出映像，再从「应用程序」打开。无需开发者账号。
2. 本包使用本地临时签名，未经 Apple 公证。如果仅提示无法验证开发者，请核对下载来源和摘要后，到「系统设置 → 隐私与安全性」找到 Square Light，点「仍要打开」并确认。[Apple 说明](https://support.apple.com/zh-cn/102445)

点窗口的 × 只是隐藏面板。点菜单栏闪电图标找回。要刷机请先选「退出并释放 USB」。[面板操作图](macos.md)

## Windows · 解压后双击

1. 下载 [Windows x64 ZIP](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Windows-x64.zip)，右键「全部解压」。把 `Start.cmd` 和 `runtime` 留在一起，双击 `Start.cmd`，保留启动窗口。若 SmartScreen 只提示未知发布者，核对来源与摘要后才选「更多信息 → 仍要运行」。无需安装 Python。
2. 在自动打开的本机浏览器中点「连接并读取」。没有自动弹出时复制启动窗口的完整本机地址，不要分享它。确认频道、ID、灯组后勾选授权。点加减号或开关立即向对应灯组发射设置。
3. 用完点「退出面板」。只关网页不会退出，也可以在启动窗口按 Ctrl+C。预览版支持 V24 只读状态、分组开关与微调，不提供试闪。需要高级功能可看[命令行](cli.md)。

两个平台如遇文件损坏、恶意软件警告、组织策略拦截或摘要不符，请停止打开，不要关闭系统安全防护。

## 刷好以后

把灯设为无线电 RX，组别选 A 或 B。**本网页刷入后预设为 CH01、ID 关闭**。未重刷的已有板保留历史地址。频道、无线 ID 都要和灯一致。面板读到的是板端状态，灯端没有确认回传。曝光同步仍由机顶引闪器处理。

没有串口时先换数据线，拔掉其他板子，退出控光程序。必要时按住 BOOT、点一下 RST、松开 BOOT，再选端口。清空和写入期间不要断电。已校验通过但未重启时，松开 BOOT 后重新插线即可。若写入中断或结果未知，先核实板端状态，不要盲目擦除或重刷。

## 可选的文件校验

下载 [SHA256SUMS.txt](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/SHA256SUMS.txt) 和需要的安装包。在文件所在目录运行对应命令，对照清单中同名文件的 64 位摘要。

- Mac 终端用 `shasum -a 256 Square-Light-Mac-arm64.dmg`
- Windows PowerShell 用 `Get-FileHash .\Square-Light-Windows-x64.zip -Algorithm SHA256`

[3D 打印附件](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-SuperMini-R11-STL.zip) 里有外壳、键帽、试片与装配图，不含打印机配置或 G-code。
