# Windows 与脚本控光

[主页](../README.md) · [硬件识别](hardware.md) · [Agent 操作边界](../AGENTS.md)

`tools/remote.py` 通过板载 USB 串口操作 V24 控制器。命令行只接一块控制器。macOS 上运行 Square Light 时自动走本机 HTTP，避免两个程序争用串口。Windows 走 COM 口，**不需要 macOS 应用**。COM 识别已做离线测试，实际 Windows 硬件尚待验证。

## Windows 不装开发环境

只需要读状态和基本控光时，下载 [Windows x64 便携预览版](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/releases/download/v24.1-easy.1/Square-Light-Windows-x64.zip)。全部解压后双击 `Start.cmd`。它在本机浏览器显示面板，复用下面的串口核心。[使用和退出](easy.md)

## Windows 上从源码开始

把 ZIP 完整下载后，解压到较短的本地目录，例如 `C:\src\Godox-Square-Remote`。打开含 README.md、tools 的那一层目录，在 PowerShell 执行以下命令。使用 Python 3.10 或更新版本。无需激活虚拟环境。

```powershell
py -3 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r tools\requirements.txt
.\.venv\Scripts\python.exe tests\test_remote.py
.\.venv\Scripts\python.exe -m serial.tools.list_ports -v
.\.venv\Scripts\python.exe tools\remote.py state
```

先关闭串口监视器等占用 COM 口的软件。若设备不止一块，工具会停止。若只有源码没有硬件，先做前三步。从 GitHub 下载的 ZIP 不包含 Git 历史。要跟踪更新或提交修改，请克隆[项目仓库](https://github.com/Jie-gongyuanqian/Godox-Square-Remote)。

## macOS

```sh
python3 -m venv .venv
.venv/bin/python -m pip install -r tools/requirements.txt
.venv/bin/python tools/remote.py state
```

下文以 `python` 代表刚才的虚拟环境解释器。在 Mac 上，Square Light 已开启但 USB 未就绪时，工具会报告错误，不会抢占串口或自动重发。

## 读状态和保存布光

```sh
python tools/remote.py state
python tools/remote.py step
python tools/remote.py hss
python tools/remote.py export setup.local.json
```

导出只写新文件。`cfg` 是持久配置，`output` 是当前输出，含 SOLO 的临时状态。`requested` 提供可读的功率。`sent` 是组掩码，`frames` 是本次发送帧数。它们都不能替代灯屏读数。

```sh
python tools/remote.py step 0.3 --apply
python tools/remote.py save 2 --apply
python tools/remote.py import setup.local.json --apply
```

`save 2` 会覆盖 P2。普通导入只改控制器设置。若导入将移除显示组，程序会拒绝普通导入。确认旧地址及关灯影响后，才可追加 `--send --channel CH --id ID` 允许先关闭被移除的组。无屏版拒绝关闭 USB 的设置。

## 实际发射

下列命令会影响同地址灯具。示例地址仅作演示，按现场 `state` 返回的 `cfg.ch` 和 `cfg.id` 替换。ID 关闭用 0。先确认同地址没有其他人的接收灯，再单条执行。

```sh
python tools/remote.py set A - 1/64 --send --channel 10 --id 7
python tools/remote.py set B - + --send --channel 10 --id 7
python tools/remote.py mode B OFF --send --channel 10 --id 7
python tools/remote.py mode B M --send --channel 10 --id 7
python tools/remote.py solo A --send --channel 10 --id 7
python tools/remote.py solo off --send --channel 10 --id 7
python tools/remote.py set preset 2 --send --channel 10 --id 7
python tools/remote.py sync --send --channel 10 --id 7
```

`set A - 1/64` 中间的 `-` 表示沿用当前组模板。`sync` 重发设置，不触发闪光。`test A` 会实际闪光，需要单独授权、匹配地址和 `--send`，确认现场安全后才执行。发射超时先看灯屏并查询状态，不自动重试。
