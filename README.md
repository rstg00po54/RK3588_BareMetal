# RK3588 裸机开发

面向 Rockchip RK3588/RK3588S 的独立裸机系统与 Bootloader。

## 开发路线

- MaskROM 与 USB 下载
- SRAM 程序执行
- ARM64 启动
- UART 与时钟
- DDR 初始化
- 异常级别
- MMU 与 Cache
- GICv3 与定时器
- SMP 多核
- 内核与 Shell
- 外设驱动

## 当前进展

自研 DDR1848 初始化已在当前 RK3588S 板卡上通过 DDR 读写、C 程序执行、BootROM 交接及原厂 USBPlug 集成测试。详见 [DDR1848 实机验证记录](boot/ddr1848/README.md)。

## 默认构建（CMake）

需要 CMake 3.20+、GNU AArch64 交叉工具链和 Python 3。默认一次生成当前系统的所有正式镜像，不需要分别指定目标：

```sh
cmake -S . -B build
cmake --build build -j
```

产物统一在 `build/bin/`：`code471.bin`、`code472.bin`、`rk3588-loader.bin`、`hello.bin`、`emmc.bin`、`mipi.bin`，以及 DDR 内部使用的 `stage2.bin`。CMake 直接调用 GCC/LD/objcopy 与打包工具，Python 只用于镜像检查及 USB 通信。

```sh
# 已运行 Loader 时，仅热更新，不断电
sudo python3 tools/hotload-ddr.py build/bin/code472.bin --run
# USB 重新枚举后，上传独立应用
sudo python3 tools/ddr-app.py build/bin/hello.bin
sudo python3 tools/ddr-app.py build/bin/emmc.bin
sudo python3 tools/ddr-app.py build/bin/mipi.bin
sudo python3 tools/ddr-shell.py apps
```

冷启动时只允许在 MaskROM 使用 `sudo rkdeveloptool db build/bin/rk3588-loader.bin`，禁止用于 Flash 写入。旧 Makefile 与脚本保留用于历史诊断，不再作为默认构建入口。CMake 迁移尚需 GNU 工具链编译与板卡验证。

## MIPI-DSI 显示驱动

原 [RK3588_MIPI_BareMetal](https://github.com/rstg00po54/RK3588_MIPI_BareMetal/tree/84a8f6596c59dbe2e087ee52a3c35c1ec07f82aa) 的完整文件快照已导入 [drivers/display/mipi](drivers/display/mipi)，保留原目录、源码、测试、诊断程序与文档。

- `make mipi-build`：交叉编译 MIPI C 驱动对象。
- `make mipi-test`：运行 MIPI 主机单元测试。
- `make mipi-c-draw`：编译第45阶段 CODE472 绘图诊断（尚待目标编译与实机复验）。
- `make mipi-clean`：清理 MIPI 模块构建产物。

当前为仓库级整合；MIPI 原有打包脚本仍使用原厂 DDR，不代表自研 DDR + MIPI 联合启动已验证。后续须验证 CODE471/CODE472 交接、显存和栈地址、板级电源与时钟配置。诊断镜像仅限 RAM 执行，不得用于 Flash 写入。

详见 [整合说明](docs/ddr-mipi-integration.md)。

## 工程目录与常用命令

- `boot/ddr1848/`：当前自研 DDR 驱动，正式代码在 `core/`、`vendor/`、`physical/`。
- `boot/ddr1848/tests/`：DDR 单元测试和原始对照夹具。
- `boot/sram/`：可复用的 SRAM Shell、USB Monitor 与应用 ABI。
- `boot/sram_app/`：通用应用示例与只读 DDR 探测。
- `drivers/display/mipi/`：MIPI 显示模块。
- `reference/rkbin/`：必要的原厂固件及打包工具。
- `docs/`：技术记录。

```sh
make ddr1848       # 自研 DDR RAM-only 构建
make ddr1848-handoff
make ddr1848-usbplug
make mipi-build
make mipi-test
make sram
make sram-app
```

早期 v02–v09 和独立 DDR528 实验已移出主分支。正式 DDR1848 内部的低频初始化、训练和升频流程仍然保留。详见 [工程整理说明](docs/repository-layout.md)。
