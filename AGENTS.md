# Godox Square Remote · Agent 操作说明

先按 [三路线安装指南](docs/AGENT_INSTALL.md) 分流。板型和目标未说明时，先问用户手头是哪块板、想走路线 1、2 还是 3。路线 1 只使用 `firmware/supermini-ble-v1/` 和 `mobile/`，按 [SquareV1](docs/ble-protocol.md) 操作。路线 2、3 不构建移动端，不配置 Apple 账号或 Team。下文串口、V24 及刷写命令只适用于路线 2、3。

控制器负责 M 档调光，机顶引闪器负责曝光同步。用户要求查资料、构建、上传或只读检查时，不附带烧录、试闪或拍照。沿用用户已给出的操作范围，勿自动重试可能已发射的命令。

## USB 只读识别

1. 先运行 `python -m serial.tools.list_ports -v`，macOS 关注 `/dev/cu.usbmodem*`，Windows 关注 COM 口。用插拔差异和设备序列号区分同型号串口。不要用列表首项猜测目标，不把真实 MAC、个人路径或令牌提交到仓库。
2. 已有 V24 系统先运行 `python tools/remote.py state`。Square Light 启动时通过本地 HTTP 查询。程序拒绝、超时或返回 409 时先核对 USB，勿绕开面板另开串口。检查 `cfg.v`、`cfg.ch`、`cfg.id`、`cfg.active`、`output`、`locked` 和 `solo`。`frames=0` 是只读查询的预期结果。设备离线不等于固件损坏。
3. 需要确认芯片且用户允许复位时，退出面板并关闭串口监视器。用 esptool 5 执行 `python -m esptool --port "$PORT" --connect-attempts 1 flash-id`，必要时单独读取 `chip-id`。这些命令不写 Flash，但会重启设备。以实际串口替换变量。识别不清时让用户只接目标板或提供板型。
4. `303A:1001` 是两款板共用的 USB 标识。微雪 2.16 英寸方屏应为 S3、16 MB Flash、8 MB PSRAM。SuperMini N4R2 应为 S3、4 MB Flash、2 MB PSRAM，固件不启用 PSRAM。芯片报告不能证明屏幕型号。目标为 C3、圆屏或识别冲突时停止。

## 方屏和 USB 版构建与烧录

- 两个项目共享 `source/main`，仅 `headless/main` 定义 `HEADLESS_USB_ONLY`。不得用方屏 BSP 或 16 MB 分区构建无屏版。维护 `pad24` 的 50 字节布局、旧配置迁移、射频队列和 V24 CRC 回执。改共享逻辑后按[构建指南](docs/build.md)检查两个目标。
- 烧录前核对用户授权、板型、实际 Flash、MAC 和目标端口。再次确认无串口占用。备份原 Flash 至仓库及同步目录之外，避免覆盖历史备份。只刷新用户指定的 ESP32，不更新相机、灯或引闪器。
- SuperMini 从源码构建后可用 `python headless/flash.py --port "$PORT" --mac "$MAC" --backup "$BACKUP"`。脚本先备份再写入并回读校验。方屏从 `source` 构建后，兼容分区可用 `idf.py -p "$PORT" app-flash`。空白板用 `idf.py -p "$PORT" flash`。使用 Release 单文件时严格按[偏移和备份说明](docs/hardware.md)。factory 文件从 0 写入，覆盖 NVS。app 文件从 0x10000 写入。
- 连接失败时停止重复复位。按实物标注让用户按住 BOOT，点按 RESET 再松开 BOOT，或按住 BOOT 接入 USB。等对方确认后重新枚举和核对身份。若写入验证已成功，只处理重启，不重复写入。
- 复位后运行 `python tools/remote.py state`，确认 `ok=1`、`cfg.v=24`、`frames=0` 和预期地址。方屏和网页首刷空板的发射棒预设 CH01 / ID OFF。未写入初始配置的发射棒源码构建回退为 CH10 / ID07。历史配置优先，不自动换台、重发或试闪。

## 调灯和交付

- 先保存当前组、开关、功率、预设、SOLO、HSS 与地址。需要备份可调用 `export` 到本地私有文件。执行无线操作前确认同地址仅有目标设备。用实际的 `--channel` 和 `--id`，ID 关闭传 0。不要从截图猜测地址。
- `sync` 也会发射设置。调用预设、移除灯组及导入替换配置可能改变现场其他组。`test` 会实际引闪，须有对应授权，灯头朝静物、周围无人直视或对闪光敏感。单次操作后核对灯屏，超时不补发试闪。
- 离线测试、串口回执、人工核对、实拍验证分开汇报。没有灯端 ACK，不能从 `sent` 推断出光。未指定保留新值时恢复测试前的状态，无法恢复要明确告知。
- 提交前检查暂存差异、文件清单和隐私。不要提交完整备份、令牌、个人配置、日志或构建缓存。发布镜像另查嵌入路径及校验值。未经要求不改变可见性、不发布草稿、不覆盖现有标签。
