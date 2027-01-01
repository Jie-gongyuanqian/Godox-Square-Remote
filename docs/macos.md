# Square Light · macOS 悬浮控光

支持 Apple 芯片 Mac，macOS 14 起。仅连接一块方屏 V24.1 或 SuperMini USB 发射棒。面板直接控制闪光灯，使用 RapidRAW 时另接相机。Mac 无需直接与闪光灯建立蓝牙连接。

## 安装和找回窗口

1. 下载 [Square-Light-Mac-arm64.dmg](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Mac-arm64.dmg)，核对 [SHA256SUMS.txt](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/SHA256SUMS.txt)。双击打开，将 Square Light 拖到 Applications，推出磁盘映像，再从「应用程序」打开。[首次打开说明](easy.md)
2. 本应用使用 ad hoc 临时签名，未经 Apple 开发者签名与公证。只在确认来源并核对摘要后打开。若 macOS 阻止打开，按 [Apple 官方说明](https://support.apple.com/zh-cn/102445) 在「系统设置 → 隐私与安全性」中处理单个应用。不要对下载目录执行 `xattr -cr`，它会递归清除扩展属性。系统提示损坏或有恶意软件时请停止，重新核对安装包，或[自行构建](build.md)。
3. 点击窗口右上角 × 只隐藏面板。点击菜单栏闪电图标，选择「显示或隐藏控光面板」即可找回。也可在访达中再次打开应用。要烧录固件，请选「退出并释放 USB」。

![Square Light 1.0 悬浮窗](../preview/SquareLight.png)

## 操作

绿点表示控制器有回复，接收灯没有状态回传。找不到 USB 时检查数据线、板端串口开关和其他串口程序。界面中的「方屏」在无屏模式下指 USB 发射棒。

| 控件 | 操作 |
|---|---|
| CH / ID | 退出 SOLO 和 HSS 后改控制器地址，另在灯身调到相同地址 |
| EV、HSS | 步进可选 1.0、0.3、0.1 EV。超低组 HSS 下限 1/16，退出时恢复原功率 |
| A–D | 在卡片上滚轮或双指上下滑调功。点 M / OFF 开关，右键改角色和模板 |
| ALL、SOLO | 联调开启的组或临时独亮。独亮期间调功仅临时生效 |
| P1–P4 | 短按调用，长按约 0.7 秒或右键保存 |
| SYNC | 重发可见组含 OFF、功率与 HSS，不试闪 |
| 试 A 等 | 所选组试闪一次，其他组临时关闭后恢复。两次试闪至少间隔 4 秒 |

快捷键默认关闭。右上角键盘按钮启用后，在面板显示期间按住 Control + Option，配合 ↑ ↓ 调功，← → 切组，空格试闪。与 VoiceOver 冲突时请保留关闭。试闪前让灯头避开人眼，确认周围没有对闪光敏感的人。

## 脚本共用串口

面板单独持有串口，只监听 `127.0.0.1:18685`。`tools/remote.py` 使用保存在当前账户下的临时令牌，可调用 `GET /v1/state` 或 `POST /v1/command` 对应的接口。CLI 通过 POST 发送 V24 命令。不要上传令牌或转发端口。详见[命令行指南](cli.md)。

曾在方屏上做过一次物理拔插，从系统重新出现设备节点到收到有效状态为 0.177 秒，不含系统枚举耗时。RapidRAW 在前台时点击、滚轮调光后仍在前台，该次未接相机验证实时取景。
