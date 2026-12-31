# 从源码构建

两个 ESP-IDF 项目均面向 ESP32-S3。实测构建环境使用 ESP-IDF 6.2，提交 `25fe69f946311abdaf9ad56591f25fedbc20ac98`。射频部分依赖底层接口，其他版本需验证。使用同一 IDF 环境中的 Python，先运行 `idf.py --version`。以下路径从仓库根目录开始。

## 方屏

```sh
cd source
idf.py reconfigure
python prepare_bsp.py
idf.py build
idf.py size
```

使用提交的 sdkconfig 和 dependencies.lock。首次配置需取得依赖。脚本核对微雪 BSP 文件摘要后再调整显示缓冲、锁返回值与初始息屏设置（延后至首帧刷新后再亮屏）。遇到未识别版本先核对依赖，不要跳过摘要检查。应用输出为 `source/build/sr_txinit_probe.bin`。

## SuperMini

从根目录进入 `headless` 后执行 `idf.py build` 及 `idf.py size`。目标只定义无屏版宏，输出 `headless/build/square_usb.bin`。编译选项会去除共享源文件的宿主路径。分区与更新见[无屏工程](../headless/README.md)。

## 离线测试与打包

在具备 Clang、Swift 和 macOS SDK 的 Apple 芯片 Mac 上执行。前两条不访问硬件。第三条编译并验证应用、用虚拟串口测试面板与 V24 固件控制逻辑。最后一条要求两个固件已构建。

```sh
sh tests/check.sh
python tests/test_remote.py
sh macOS/source/tests/check.sh
sh tools/package.sh
```

输出在 `dist/assets/`，包含两组完整与升级镜像、Square-Light.zip 和 SHA256SUMS。打包前清理旧的同名输出，避免混入其他版本。应用使用本机临时签名。发布前核对证书状态、隐私、板型和校验值，分清离线测试和实机结果。
