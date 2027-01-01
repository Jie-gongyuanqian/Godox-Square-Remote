# Square Light 桌面版发布工具

玩家请直接看[小白上手](../../README.md)与[首次打开](../../docs/easy.md)。以下命令供维护者使用，从完整仓库根目录运行。打包和离线检查不读取串口，不需要签名账号。

## 网页与固件

[刷机入口](../../docs/index.html)、[清单](../../docs/manifest.json)、`docs/flash/` 和 `docs/.nojekyll` 构成静态站点。GitHub Pages 选择 `main /docs`。使用 HTTPS 或 localhost，避免以 file 协议打开或嵌入 iframe。项目路径、清单和模块使用相对地址。外部链接只用于下载、文档和许可。

网页在浏览器内运行 [ESP Web Tools](https://esphome.github.io/esp-web-tools/) 10.5.2 的安装组件与写入流程。调整了模块引用、中文确认、重启及错误处理，禁用组件的通用擦除选项和调试入口。[esptool-js](https://github.com/espressif/esptool-js) 0.7.1 负责原生 Web Serial。运行时不加载 CDN，无设备上报。设备身份仅在当次连接中比较。第三方代码、修改与许可见 [vendor](../../docs/flash/vendor/)。重新生成前请核对依赖版本、来源和摘要。

```sh
python3 tools/easy/vendor.py
```

也可在命令最后加缓存目录，内放 `esp-web-tools.tgz`、`esptool-v7.tgz`、`pako.tgz`、`atob.tgz`。脚本核对固定的 npm SHA-512。不要单独替换压缩后的模块。

### 重新生成首刷镜像

使用[项目的 ESP-IDF 6.2 环境](../../docs/build.md)、ESP-IDF 配套 Python、esptool 5 和主机 C 编译器。维护者先检查源代码和工作目录。请在同一份干净检出中构建，避免复用其他板型的产物。

```sh
(cd headless && idf.py -D IDF_TARGET=esp32s3 build)
python tools/easy/firmware.py
python tools/easy/qa/check.py
```

只使用 `headless` 的 V24.1 USB 应用。合并镜像从 0 写入，引导程序在 0，分区表在 0x8000，NVS 在 0x9000，PHY 所在的 0xF000 保持全 FF，应用在 0x10000。DIO，80 MHz，4 MB，关闭 PSRAM。镜像只覆盖到应用末尾。构建时间可能影响摘要，必须把同次生成的 BIN、清单和 `pins.js` 一起审核和提交。仓库默认忽略 BIN，镜像目录的规则仅放行这个文件。

`seed.c` 从 USB 的 `factory` 复制 50 字节，单独把 ch、id 设为 1、0，经 `valid_profile` 验证后写入独立的 `pad24/cfg` 初始配置。其余 48 字节保持原值。没有读取实板、用户备份或移动端项目。仅适用于空板和用户明确同意清空的非 Square Light 新板。网页首刷预设与未写入配置时源码中的恢复值不同。

网页先下载并核对清单和镜像 SHA-256。显示「固件文件已校验」时还没有访问串口。选择串口后核对 USB、S3、安全状态、PSRAM 类型、Flash 容量和整片 4 MiB 摘要。

- 空板确认仅在整片 4 MiB 摘要与全 FF 匹配且设备身份一致后显示。勾选板型及选择串口后，还需独立勾选「我确认给这块空板刷入 USB 固件」并点「确认刷入」。初始焦点在取消按钮，确认仅对当前串口会话、检查结果及本次请求有效。空板流程不会整片擦除。
- 提交后再次核对文件、芯片身份、容量与整片摘要。复核期间仍可取消，压缩完成后在首条写指令前再次核对设备。90 秒未确认、取消、页面退出、复核中掉线或检测到换板均终止本次操作。已经发出写入指令后断线，板端可能部分写入，不自动重试。
- 非空时先独立比较 0x10000 起的 USB 应用摘要，配置不同也会保护相同应用。再检查已知 [ESP-IDF 项目名](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-reference/system/app_image_format.html) 和 pad21 至 pad24、sqble 系列配置命名空间。检查主应用头、分区表与已知配置区，按表补查其他应用槽的头部。读取两次进行比对，同步消费并核对 [stub 读取尾帧](https://docs.espressif.com/projects/esptool/en/latest/esp32s3/advanced-topics/serial-protocol.html)。不上传或存档。识别到 Square Light 或读取异常均停止。
- 未发现已知标识时，网页不推断具体是 Blink。仅当使用者确认可以清空，勾选并点「清空并刷入」才可进入覆盖流程。取消、超时、断连或重新选板都清除确认。每次操作复核设备身份、容量、原数据摘要和待刷文件。仅覆盖流程调用一次整片擦除，确认仍是原板且全片为 FF 后才写入。清空异常、换板或原数据变化时终止。写入后核对板端摘要，不自动重试。

MD5 仅用作设备协议的读写一致性检查。识别规则不能保证覆盖所有自定义固件或判别 PCB 型号。已使用过的控制器请参阅[备份和升级](../../headless/README.md)。网页没有自动备份。

## 两个桌面包

```sh
sh tools/easy/mac-dmg.sh
python3 tools/easy/windows.py
```

默认写入 `dist/easy`，已有同名文件会停止。两个脚本的首个参数都可指定另一个空目录。

- **Mac** 需要配备 Clang、Swift、macOS SDK 和系统磁盘工具的 Apple 芯片 Mac。在临时目录从 [macOS/source](../../macOS/source/) 构建，核对 arm64、本地临时签名、Applications 链接和 Finder 布局，生成只读压缩 DMG。用户需 macOS 14 或更新版本。没有 Developer ID 公证。随包的 Finder.layout 只含窗口选项与三个项目的位置，需重建时使用 `finder_layout.py` 和 ds-store 1.3.4。
- **Windows** 维护者可用 Python 3.10+ 跨平台打包。脚本下载 [CPython 3.14.11 x64 嵌入版](https://www.python.org/downloads/release/python-31411/) 与 [pySerial 3.5](https://pypi.org/project/pyserial/3.5/)，核对 SHA-256。可将含 `python.zip`、`serial.whl` 的缓存目录作为第二个参数离线使用。包内含相关许可。复用 [remote.py](../remote.py)，本机浏览器面板仅监听回环地址。首次连接由用户发起，读取后再授权发送，通信不明时停止。请勿分享含会话凭证的本机地址。

## 离线回归

在 Mac 主机使用 Python 3.10+、cc、zlib。浏览器测试还需要 Node.js、Playwright 和可用的 Chromium，可通过 `CHROME` 指定浏览器可执行文件。本次用 Node 24 与 Playwright 1.62.1 运行。所有串口、射频与板端状态均由测试进程模拟。

```sh
python3 tools/easy/qa/check.py
sh tests/check.sh
python3 tests/test_remote.py
sh macOS/source/tests/check.sh
node tools/easy/qa/web.cjs
python3 tools/easy/qa/windows.py
WEB_UI=1 python3 tools/easy/qa/windows.py
```

- `check.py` 可额外指定 `docs` 和含三个附件及 SHA256SUMS.txt 的目录，验证网页资源、ESP 段校验、分区、NVS CRC 和附件摘要。
- `web.cjs` 从 127.0.0.1 的项目子路径启动，模拟 SLIP、压缩分块与板端校验，对发出的镜像解压并逐字节比较。覆盖两类确认互斥、校验未完成、回车、撤回勾选、超时、复核中取消、会话切换、旧确认重放、换板、断线、安全保护、容量、文件错误和写入失败。
- `windows.py` 测试脚本使用仓库的虚拟控制器和刷机镜像里的配置，可传入解压后的 `Square-Light/runtime` 目录。它验证协议、地址、一次性授权、超时和操作顺序。原生 COM、SmartScreen、Gatekeeper、USB 下载模式与上电后灯端表现还需要实机验收。

## 发布

在 [GitHub Releases](https://docs.github.com/en/repositories/releasing-projects-on-github/managing-releases-in-a-repository) 使用与首页一致的标签 `v24.1-easy.1`。让标签指向含本次源代码和镜像的提交。维护者单独核对 R11 附件后，在只含 3 个附件的发布目录中生成清单。

```sh
shasum -a 256 Square-Light-Mac-arm64.dmg Square-Light-SuperMini-R11-STL.zip Square-Light-Windows-x64.zip > SHA256SUMS.txt
shasum -a 256 -c SHA256SUMS.txt
```

发布前检查差异、解包后的文件树以及镜像中的字符串，只提交计划内的文件，排除开发机路径、密钥、设备标识、日志、实拍、用户配置、备份和构建缓存。一起保留仓库及依赖许可。不要把 iPhone 拍摄实验、V25 BLE 或方屏镜像放进这个刷机入口。
