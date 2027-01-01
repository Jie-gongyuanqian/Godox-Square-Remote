# V24.1 无屏 USB 发射棒

适用于 ESP32-S3 SuperMini N4R2。用原生 USB 数据口连接 Mac，USB Serial/JTAG 提供 CDC 串口。只接一块控制器，启动 Square Light 即可。开机、连接和查询均不向灯发包。先核对两灯 RX 分组、频道和 ID，再按 SYNC。相机曝光时的同步引闪仍由热靴上的 X5C 负责。

[网页首刷](https://jie-gongyuanqian.github.io/Godox-Square-Remote/)会另写一份全新的初始配置，只把地址设为 **CH01、ID 关闭**。无需按 BOOT 配对。网页在整片校验为空后要求再次勾选并点「确认刷入」。相同 USB 应用和已知 Square Light 标识会触发保护。带出厂程序的新板经用户勾选并点「清空并刷入」后，会先清空整片 4 MB Flash。不能确认旧数据可丢弃时请取消并先备份。[桌面安装包](../docs/easy.md)

仅在未预置配置、无历史数据的源码构建路线，设备在 `pad24` 初始化为 CH10、ID07，A 使用改版 iT32 模板，B 使用 1/256 模板，均为 M 1/64。C、D 隐藏，HSS 关闭。已有配置优先，改频道无需重刷。操作后建议等两秒再断电。在仓库根目录用 `python tools/remote.py state` 只读查询。发射时必须指定实际地址，详见[脚本说明](../docs/cli.md)。灯具没有回传，功率应看灯屏核对。

## 构建和更新

在与方屏工程相同的 ESP-IDF 6.2 环境中，从仓库根目录执行以下命令。开发板应保留 GPIO0 下载功能。固件不读取 BOOT 键，不驱动板载 LED。

```sh
cd headless
idf.py build
idf.py size
```

退出 Square Light 释放串口。核对原生 USB 设备的序列号和端口后，把以下命令中的变量设为实机值。备份路径应位于仓库外，文件须尚不存在。

```sh
python flash.py --port "$PORT" --mac "$MAC" --backup "$BACKUP"
```

脚本使用 ESP-IDF 自带的 esptool 5，核对 USB 标识、芯片 MAC、S3 型号和 4 MB 容量。在同一串口会话中备份原 4 MiB，再写入并验证引导程序、分区表和应用。不会整片擦除。请保护备份，其中可能有旧设备的个人配置。手动进入下载模式时先按住 BOOT，点按 RESET，松开 BOOT，再确认串口路径。

| 区域 | 偏移 | 容量 |
| --- | --- | --- |
| NVS | 0x9000 | 0x6000 |
| PHY | 0xF000 | 0x1000 |
| 应用 | 0x10000 | 0x3F0000 |

## 共用代码与差异

- 仅此目标定义 `HEADLESS_USB_ONLY=1`，共用 `source/main` 的发包队列、射频引擎、V24 串口协议和配置格式。组件清单不载入方屏 BSP、LVGL、面板、触控或实体键。方屏仍从 `source/` 构建。
- PSRAM 关闭。发射波形静态保留 64,512 字节内部 RAM。接收解码任务借用硬件 IQ 窗口，归还后再采集或播放，省去方屏的多帧 PSRAM 接收缓存。被动监听的吞吐量可能下降，发射队列不变。继承的被动解码过滤器固定 CH10 / ID07，发射频道按配置选择。
- 保留配置内亮度、息屏等兼容字段，无屏版不启动息屏及锁屏逻辑。导入关闭 USB 的配置会返回 `USB_REQUIRED`，避免失去唯一的控制入口。
- Release 中 Touch 开头的镜像仅适配方屏。裸板如需完整回退，应使用同一块裸板的 4 MiB 原始备份。

## 离线回归

在 `headless` 目录运行以下命令。测试只检查状态逻辑，不访问设备。

```sh
mkdir -p build
cc -std=c11 -Wall -Wextra -Werror -DHEADLESS_USB_ONLY=1 -I../source/main test.c ../source/main/preview.c -o build/test-usb
./build/test-usb
```
