# SquareV1 · ESP32-S3 SuperMini 控光实验固件 1.1

本版 iPhone 或 Apple Watch 通过 BLE 指定灯组和功率，SuperMini 自行发射神牛 2.4 GHz 设置。板子只需要供电。两端通过 WatchConnectivity 同步密钥和预设名称，控光时一端直连。旧版手表客户端使用 SquareLab 协议，不能直接连接本版。

- [BLE 协议、UUID、指令和完整快照](../../docs/ble-protocol.md)
- [Mac 验收工具](tools/ble.py) · [离线测试](tests/check.sh)
- 目标为 SuperMini N4R2，ESP32-S3，4 MB Flash，禁用 PSRAM。方屏工程与正式 USB 固件保持独立。
- 板端按 V24.1 处理功率、模板、静音、SOLO、联调、预设、HSS 和地址。选组、全局配置、常规场景、P1–P4 由 NVS 的 `sqble1/cfg` 保存。临时 SOLO 在重启时退出。
- 100 ms 合并连续调功，发射时主动断开一次蓝牙，随后重新广播。早期 Mac 实灯测试从写入到重连读回约 2.1–2.4 秒。连续调整以最后一次有效输入为准。客户端收到断连后只读确认，不重放上一次操作。

## BOOT 配对与只读检查

首次启动自动生成密钥。使用 [iPhone 和 Apple Watch](../../mobile/) 时按 [路线 1](../../docs/AGENT_INSTALL.md#ble) 配对，不需要 Python。板子启动后长按 BOOT 约 2 秒，快闪松手，30 秒内在 iPhone 点「配对设备」。从旧版编译期密钥升级需重新配对，已使用 1.1 的设备先直接连接。普通重配保留旧设备权限，按满 8 秒会换密钥。详见 [配对流程](../../docs/ble-protocol.md)。

以下工具仅用于 Mac 开发验收。每次操作前让其他客户端释放 BLE。安装依赖仅影响独立的 Python 虚拟环境。

```sh
python3 -m venv .venv
.venv/bin/python -m pip install bleak==3.1.0 cryptography==50.0.2
.venv/bin/python tools/pair_check.py closed
```

分别运行 `.venv/bin/python tools/pair_check.py claim` 和 `.venv/bin/python tools/pair_check.py expire`，每次等脚本开始监听后再单独按 BOOT。前者领取、验证、确认并检查关窗，默认不落盘。后者只观察到期恢复正常广播。两者均不调灯。

若需要在 Mac 用 `ble.py` 调功，可在私有目录中另存一份本板密钥。不要在项目目录或同步盘中保存。以下保存命令仅在确有需要时执行，要求目标文件尚不存在。

```sh
umask 077
export SQUARE_KEY_PATH="/path/to/private/board-key"
.venv/bin/python tools/pair_check.py claim --save "$SQUARE_KEY_PATH"
.venv/bin/python tools/ble.py
```

无指令时只读和验签。下面每个例子独立执行，先看当前状态并记下原值。仅在自己的灯和对应地址上测试。`ok` 表示板端完成，灯屏需另行查看。脚本禁止试闪，不自动重试。

```sh
# 以下假设 CH11、ID07。实际操作前核对灯屏。
square_check() { .venv/bin/python tools/ble.py --ch 11 --id 7 "$@"; }

# 纯配置，无射频。改为 0.3 EV，拔插后只读核对 step=3，再恢复。
square_check 'step 0.3'
square_check
square_check 'step 1.0'

# 发射设置。A 组连续三个目标合并为一轮，再单独调回。
square_check 'set A - 1/64+0.3' 'set A - 1/64+0.7' 'set A - 1/32'
square_check 'set A - 1/64'
```

### 四组、SOLO 和预设

只在有权限控制 A–D 全部灯组的独立环境中逐项操作。两灯现场可以只跑离线测试。下例从首次上电默认配置开始。指定其他灯型时请先修改模板。

| 验证 | 依次单独执行 | 检查 |
|---|---|---|
| 加组 | `square_check 'group C add L'`、`square_check 'group D add S'` | `active=15`，新增组静音 |
| 四组 M | `square_check 'set C - 1/64'`、`square_check 'set D - 1/64'` | `out=[15,60,60,60,60]` |
| ALL | `square_check 'set link +'`、`square_check 'set link -'` | 四组同调再恢复 |
| SOLO | `square_check 'solo C'`、`square_check 'solo off'` | `out[0]` 从 4 回到 15，`live[0]` 保持 15 |
| 保存 | 确认 P4 可以覆盖后，`square_check 'config save 4'` | `p[3]` 为 `[15,15,60,60,60,60,0]` |
| 掉电 | 收到 `ok` 后断电重接，再 `square_check` | `status=boot`、`frames=0`，预设和常规场景保留 |
| 调用 | `square_check 'mode C OFF'`、`square_check 'set preset 4'` | C 恢复 M，调用重发场景 |
| 恢复两组 | `square_check 'group D remove'`、`square_check 'group C remove'`、`square_check 'group C type S'` | 对移除组发 OFF。默认掩码回到 3，模板回到 XSSS |

## 构建与恢复

使用 [ESP-IDF 6.2 对应提交](https://github.com/espressif/esp-idf/tree/25fe69f946311abdaf9ad56591f25fedbc20ac98)，加载其环境。底层射频代码与版本有关。构建无需任何密钥。加载对应 ESP-IDF 环境后，在本目录执行以下命令。

```sh
idf.py -B build -D IDF_TARGET=esp32s3 build
sh tests/check.sh
```

**仅适用于现有兼容板的应用区升级。空白板首次全量烧录尚未单独验证。** 应用镜像为 `build/square_ble_v1.bin`。严禁从地址 0 写入此文件。不要混用 USB 版或方屏版刷机脚本。

1. 先确认目标为 ESP32-S3 SuperMini N4R2、串口和板子身份唯一，实际 Flash 为 4 MB。检查引导程序与镜像兼容，未启用与镜像不兼容的加密或安全启动。退出串口工具。板端 NVS 可能含密钥，备份保留在本地私有目录，勿上传。
2. 已获刷写授权时，用 ESP-IDF 环境里的 esptool 5 做整板备份和校验。先将 `PORT` 设为核对过的串口，`BACKUP` 设为仓库和同步盘之外的新文件路径。

```sh
(
  set -eu
  : "${PORT:?先核对串口}" "${BACKUP:?请指定私有备份路径}"
  umask 077
  test ! -e "$BACKUP"
  python -m esptool --chip esp32s3 --port "$PORT" read-flash 0 0x400000 "$BACKUP"
  python -m esptool --chip esp32s3 --port "$PORT" verify-flash 0 "$BACKUP"
  python -m esptool --chip esp32s3 --port "$PORT" verify-flash 0x8000 build/partition_table/partition-table.bin
)
```

3. 核对 [分区表](partitions.csv) 和既有引导程序。以上任一检查失败或兼容性不明就停止。全部通过后才写入并校验应用区，保留 NVS。

```sh
python -m esptool --chip esp32s3 --port "${PORT:?先核对串口}" write-flash 0x10000 build/square_ble_v1.bin &&
python -m esptool --chip esp32s3 --port "$PORT" verify-flash 0x10000 build/square_ble_v1.bin
```

4. 重新启动后只连接读状态。无历史配置时为 CH11 / ID07。出现异常先停，回退时只从同一块板的已校验备份中提取原应用区，按原布局恢复，避免覆盖 NVS。

## 离线验证与来源

`sh tests/check.sh` 使用 C 编译器、ASan、UBSan、Python 标准库以及 Mac 上的 Swift CryptoKit，检查状态机、离线编码、BOOT 按键与窗口计时、协议示例。没有蓝牙、串口或射频操作。试闪仅检查内存中的指令序列。

`main/pairing.h` 和 `main/envelope.h` 处理 BOOT、LED、配对和 NVS 密钥。`main/engine.h` 负责协议到 V24.1 的映射和射频计划。`main/main.c` 负责 NimBLE、签名、NVS、合并调度和射频切换。`vendor/` 保留 [V24.1 对应提交](https://github.com/Jie-gongyuanqian/Godox-Square-Remote/tree/eb8500c35c4c88f0aff03c9bf6683832361298df) 的 16 份源文件。射频部分源自 [Ran-ying/esp32-godox-flash](https://github.com/Ran-ying/esp32-godox-flash/tree/c05b3a99139216fc5a53d371445a7ecc348fe88a)。保留各源文件的许可标记、[GNU GPLv3](LICENSE) 和 [ESP-IDF 许可](licenses/ESP-IDF.txt)。本实验不包含灯具或相机固件。
