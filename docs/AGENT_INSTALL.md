# Square Light 安装指南 · V25 Beta

先确认两件事。**手头是哪块板？想走路线 1、2 还是 3？** 用户已说明时直接按对应路线执行。仅凭 USB 设备名无法区分这两款板。

| 路线 | 硬件 | 固件 | 控制端 | 需要 Apple 自签 |
| --- | --- | --- | --- | --- |
| [1 · 外拍蓝牙](#ble) | SuperMini N4R2，ESP32-S3，4 MB Flash | [firmware/supermini-ble-v1/](../firmware/supermini-ble-v1/) | [mobile/](../mobile/) 中的 iPhone 主控和 Apple Watch 轻量助手 | 是 |
| [2 · 桌面 USB](#usb) | 同款 SuperMini N4R2 | [headless/](../headless/) | [macOS/](../macOS/) 中的 Square Light 悬浮窗 | 否 |
| [3 · 独立方屏](#screen) | 微雪 ESP32-S3-Touch-AMOLED-2.16，16 MB Flash / 8 MB PSRAM | [source/](../source/) | 触屏、按键，可选 USB 接 Mac | 否 |

**给 Agent**　先读 [AGENTS.md](../AGENTS.md)。只在用户要求的范围内操作。下载、编译、安装 App 都不包含刷板、改灯或试闪。已有板先确认当前用途与固件，能连接就跳过刷写。需要换固件时先确认板型、端口和授权，完整备份并校验，备份留在仓库和同步盘之外。不要输出密钥、设备标识或账号凭据。

<a id="ble"></a>
## 路线 1 · SuperMini 蓝牙版

### 1. 确认板子

板上已有 SquareV1 BLE 1.1 时可直接装 App。需要升级时按 [BLE 构建与恢复](../firmware/supermini-ble-v1/README.md#构建与恢复) 核实引导程序和分区表。**本版只给出已有兼容板的应用区升级步骤，空白板首次全量烧录尚未单独验证。** 不确定分区时停在编译。不要用 USB 版的 `headless/flash.py` 或方屏镜像刷蓝牙版。

### 2. 在 Mac 用 Xcode 自签

1. 用支持目标设备系统的 Xcode 打开 [mobile/SquareLightMobile.xcodeproj](../mobile/SquareLightMobile.xcodeproj)。已提交工程和共享 Scheme，运行不需要重新生成工程或安装第三方 App 依赖。最低目标为 iOS 17、watchOS 10。
2. **由本人操作**。在 Xcode → Settings → Apple Accounts 登录自己的 Apple 账号。连接并解锁 iPhone，保持已配对手表在附近。按设备提示信任电脑，在两端「设置 → 隐私与安全性 → 开发者模式」中启用，按提示重启并确认。已经启用的设备可跳过。
3. 在蓝色工程图标下选择 PROJECT → Build Settings → All，查找 `SQUARE_APP_ID`。首次自签改成自己的唯一反向域名标识，例如 `com.yourname.squarelightmobile`。手表后缀 `.watchkitapp` 与伴侣关系自动沿用。升级时保留原 Team 和标识，避免丢失原应用的钥匙串访问权。
4. 分别选中 `SquareLightMobile` 和 `SquareLightWatch` 两个应用 Target，在 Signing & Capabilities 勾选 Automatically manage signing，选择同一个 Team。只在本地做这些改动。
5. 选择 `SquareLightMobile` Scheme 和 iPhone，按 ⌘R。若首次打开被系统拦截，由本人在「设置 → 通用 → VPN 与设备管理」核对并信任自己的开发者证书。首次运行允许蓝牙。
6. 在手表找 **Square Light**。如未出现，先看 iPhone 的 Watch App 中的「可用 App」。仍未安装就选 `SquareLightWatch` Scheme 和配对的手表单独运行。打开两端 App，允许蓝牙。

[Apple 真机运行说明](https://developer.apple.com/documentation/xcode/running-your-app-on-simulated-or-physical-devices) · [开发者模式](https://developer.apple.com/documentation/xcode/enabling-developer-mode-on-a-device)

### 3. 配对并交给手表

1. 灯先关着。给 SuperMini 接 USB 电源，控制数据走 BLE。手机已有凭据时先点「连接控光板」。首次配对时，等板子启动后按住 BOOT 约 2 秒，快闪就松手，在 30 秒窗口内点「配对设备」。选择可信环境，一次只开启一块板的配对窗口。按满 8 秒会更换密钥。
2. 核对手机读到的 CH、ID 和灯组。在「配置」看「手表 · 密钥与预设名」。先开手表 App 等它确认，仍待确认时再点「重推」。手机保存名称时无须发射灯光设置。
3. 手机点「释放给手表」，手表需要时点「连接控光板」。同一时间只有一端可直连。仅查看首页即可核对预设名称，**点击卡片会调用并发射**。用完在手表第三页断开再切回手机。
4. **验收**。通过 Xcode 的设备应用信息核对两端均为 1.4（构建 6），可启动。关闭重开后配对保留，两端轮流直连能读出相同板端状态。允许手表单独安装。若只要求装机，到这里即可结束。

[操作与截图](../mobile/README.md) · [实测范围](../mobile/Verification.md) · [SquareV1 协议](ble-protocol.md)

V25 Beta 采用手动签名。跨账号动态选择 Team、派生 Bundle ID 与 Agent 一键装机脚本留到 V25.1。

<a id="usb"></a>
## 路线 2 · SuperMini + 电脑

新手入口为[新板网页刷机](https://jie-gongyuanqian.github.io/Godox-Square-Remote/)和[Mac / Windows 安装包](easy.md)。网页只用 V24.1 USB 固件，预置 CH01、ID 关闭。整片校验为空后，由用户本人再次勾选并点「确认刷入」。带出厂程序的新板需用户本人勾选确认并点「清空并刷入」，这会清空整片 Flash。已有板先只读核对，不替用户确认清空或刷写。下文为 Mac 源码路线。

1. 用支持数据的 USB 线连接。已有 USB 正式固件时直接启动面板。需要装固件先读 [无屏版说明](../headless/README.md)、[构建指南](build.md) 和 [备份与刷写](hardware.md)，只用 `headless/` 目标。
2. 在 Apple Silicon Mac（macOS 14+）上打开已有的 Square Light。若从源码构建，需本机有 Clang、Swift 和 macOS SDK。在仓库根目录执行下列命令。脚本自行完成本地临时签名，无需 Apple 账号、Team、移动工程或设备签名。

```sh
sh macOS/source/build.sh
open "macOS/source/build/Square Light.app"
```

3. 对照 [面板说明](macos.md) 核对连接和地址。需要只读验收时按 [命令行指南](cli.md) 查询 V24 状态，预期 `cfg.v=24`、`frames=0`。不要为确认连接调用 SYNC 或试闪。

<a id="screen"></a>
## 路线 3 · 微雪方屏

核对完整型号后按 [硬件说明](hardware.md) 选择对应的方屏镜像，或按 [构建指南](build.md) 从 `source/` 构建。已装正式固件可直接开机。按 [触屏指南](touch.md) 检查主界面、频道、ID 和按键，脱离电脑也能使用。需要桌面面板时再用数据线连接 Mac，沿用路线 2 的面板步骤，保留方屏固件。全程无需移动端编译或 Apple 自签。
