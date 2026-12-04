# RK3588 裸机系统

完整中文技术文档见 [文档索引](docs/文档索引.md)。

面向 RK3588/RK3588S 的自研 Bootloader 与裸机系统。当前已实现不返回 BootROM 的 RAM 下载启动和 eMMC 自主冷启动。

## 当前实机基线

2026-12-02，RK3588S、四通道 LPDDR4X 1848 MHz、4 GiB：

- BootROM 仅下载 CODE471；自研 DDR 初始化后直接接管 DWC3，使用 EP0 接收 CODE472 并校验 CRC32。
- 常驻 Loader v11.1 在 DDR 运行，RockUSB 枚举、eMMC 8 bit SDR 初始化与 Shell 均通过。
- CODE471 64904 字节；LBA 0 起连续读取 1024 扇区（512 KiB）与参考镜像 SHA256 一致。
- 实测基线提交：`d0d4368c71ca30344b8b7d90c8c79cae35e17487`；第一轮整理 `7404cb2` 已通过编译、冷启动及 1024 扇区读取回归。
- 后续已实机验证 HS200/ADMA2、用户区首尾读写、单组及整盘擦除（首中尾抽样全零）、自研 C 上位机启动/热更新/应用上传及 USB Shell。尚未验证长期稳定性和其他板卡。

2026-12-03 自主启动新增实机基线（`33834a9`）：

- eMMC LBA64 的自研 CODE471（RKNS IDB）初始化 DDR，PIO 从 LBA2048 读取 RLB1 并校验 CODE472，不返回 BootROM、不依赖原厂 DDR/USBPlug/U-Boot。
- CODE472 在 IRAM `0xff0c1000` 执行；IRAM 与 DDR 两种 USB DMA 布局均通过自主冷启动。MST23 对照修复后，100ms SOF=803、USB DMA 总线错误=0，480Mbps RockUSB 枚举正常。
- DDR USB DMA 与 eMMC ADMA2 共享 `0x02130000`，64KiB 读取完成，53,760 字节 payload 独立 cmp 通过。
- 冷启动写擦 LBA65536..66559（512KiB）已实测通过：64KiB 随机写入及独立 cmp、512KiB 擦除全零、备份恢复并读回通过；保留原救援写入器及只读基线。专用自更新接口同版本上传、固定槽写入与主机独立读回已实测通过，之后设备识别和存储查询正常；异版本更新与掉电容错仍待验证。

详见 [自主启动、IRAM 和 USB 防火墙](docs/技术说明/eMMC自主启动与USB权限.md) 与 [冷启动 eMMC 写擦验证手册](docs/技术说明/eMMC冷启动读写验证.md)。

## 日常开发（不进入 MaskROM）

已安装支持 UPD1 的自主启动 Loader 后，正常上电即可开发 CODE472。CMake 3.20+ 提供预设，独立目录不覆盖已验证救援文件。

```sh
cmake --preset daily
cmake --build --preset daily -j
D=$(mktemp -d "$HOME/rk3588-update.XXXXXX")
sudo build/daily/host/rkboot/rkboot update-loader build/daily/bin/code472.bin "$D/old-slot.bin" --yes
```

仅在更新及读回成功后断电正常上电，执行 ls/info，检查 UART Build tag。更新为单槽，必须保留备份及救援镜像，失败不自动重启或重试。daily 只编译 CODE472/RLB1 和主机工具；CODE471/IDB 不会更新。完整构建用 daily-all。MaskROM 单镜像用 single 预设，只读对照用 readonly 预设。详见 [日常开发手册](docs/使用手册/日常开发与实测记录.md)。

## RAM 救援路径

依赖：CMake 3.20+、GNU AArch64 交叉工具链、Python 3（固件构建辅助）、libusb、GNU Readline。

```sh
sudo apt install libusb-1.0-0-dev libreadline-dev pkg-config
cmake -S . -B build/direct -DRKBOOT_HOST=ON
cmake --build build/direct -j
# 首次进入 MaskROM，只连接一台目标设备
sudo build/direct/host/rkboot/rkboot boot build/direct/bin/code471.bin build/direct/bin/code472.bin
```

默认固件只读，写擦必须显式启用相应窗口。本模式不产生 rkdeveloptool db 打包镜像。已运行 Loader 时优先热更新，不必重新训练 DDR。

```sh
sudo build/direct/host/rkboot/rkboot hotload build/direct/bin/code472.bin --run
sudo build/direct/host/rkboot/rkboot app build/direct/bin/hello.bin --run
sudo build/direct/host/rkboot/rkboot shell
```

Flash 查询/读写/擦除和应用管理详见 [rkboot 使用说明](src/host/rkboot/README.md)。旧 Python 上位机脚本保留作为恢复及专用诊断工具；日常使用 C 版。

## 兼容构建

```sh
cmake -S . -B build/rom-return -DDDR_NO_RETURN=OFF
cmake --build build/rom-return -j
# 仅在 MaskROM 下使用
sudo rkdeveloptool db build/rom-return/bin/rk3588-loader.bin
```

原版、V1–V5 及单板 Native 试验配置仍可单独选择；实验配置应使用 `-DDDR_NO_RETURN=OFF` 和独立构建目录。无返回版默认使用已实测 V4 基线，不继续追求 DDR 镜像压缩。旧 Makefile 仅用于历史实验、模型测试和 MIPI 独立诊断。

## 工程目录

正式源码统一放在 `src/`，根目录只保留构建入口、文档、工具及归档。

- `src/drivers/ddr/`：DDR 核心、训练、物理访问与原厂对照测试。
- `src/loader/`：一级启动程序（原 CODE471），负责 SRAM 入口、DDR 训练、加载 OS；`usb_download.c` 处理启动下载。
- `src/os/`：裸机运行环境（原 CODE472），包含常驻入口、eMMC 包装、Shell 与应用管理；`rockusb.c` 处理运行期 RockUSB 服务。尚不是完整的通用操作系统。

目录重构不改变 `code471.bin`、`code472.bin`、`loader.bin` 等兼容产物。完成配置后可用 `cmake --build <构建目录> --target loader-firmware` 或 `os-firmware` 单独构建对应阶段。
- `src/drivers/usb/`：公共 USB PHY、DWC3、BOT 与描述符驱动。
- `src/drivers/storage/emmc/`：eMMC 主控及卡协议。
- `src/drivers/display/mipi/`：MIPI-DSI、VOP 显示驱动与诊断。
- `src/apps/ddr/`：独立应用及入口。
- `src/include/`：应用公共 ABI。
- `archive/usb/`：早期 USB 探测及协议验证源码。
- `src/host/rkboot/`：自研 C 主机工具。
- `tools/`：旧 Python 诊断、恢复工具及正式构建辅助。
- `archive/build/`：旧版构建与兼容脚本。
- `archive/reverse/`：原厂逻辑逆向、离线对照工具。
- `reference/rkbin/`：原厂对照固件及打包工具。
- `docs/`：技术文档。

MIPI 原生 C 版经板卡使用者确认实机正常，现统一生成 `mipi.bin`，复用公共 DAP1 入口。第一阶段已将硬件会话、绘图和演示拆分（待回归），仍使用原有冷态保护。旧汇编及其专用诊断构建已删除，可从 `5ba481b` 恢复历史实验。仍仅支持指定面板冷启动后一次运行，重复初始化未验证。详见 [MIPI C 驱动](docs/技术说明/MIPI原生C驱动.md)。早期 SRAM Shell、SAP1 应用及无 USB 功能的旧 CODE472 测试已删除，历史记录可按 Git 提交查阅。后续重点为自主启动下的 eMMC 写擦安全验证、固件更新和合并启动镜像，而非继续压缩 DDR。

详见 [DDR 实机记录](src/drivers/ddr/README.md)、[维护边界](docs/使用手册/工程目录与维护规范.md)、[MIPI 整合说明](docs/历史记录/显示/DDR与MIPI工程整合.md)。

## eMMC 提速试验

默认仍使用已验证 375 kHz。独立构建 `cmake -S . -B build/emmc24 -DEMMC_SPEED_TEST=1` 验证 24 MHz legacy SDR；`-DEMMC_SPEED_TEST=2` 进一步验证约 50 MHz HS SDR。两档均只读，失败禁用存储服务；详见 [提速验证](docs/历史记录/eMMC/eMMC提速实验.md)。

## MaskROM 单镜像（实验）

新增 LOADER_SINGLE_IMAGE=ON，生成独立 loader.bin，一次下载后 DDR 初始化并执行内嵌 CODE472。不改变 eMMC IDB、RLB1 独立更新机制。182.5KiB 单镜像下载及直接枚举已实测通过；详见 [单镜像启动](docs/使用手册/MaskROM单镜像启动.md)。

构建入口 `CMakeLists.txt` 按职责加载 `cmake/DDRProfile.cmake`、`FirmwareHelpers.cmake`、`Loader.cmake`、`OS.cmake`、`Images.cmake`、`Applications.cmake`、`PackCompat.cmake`。原构建预设、对象名称及二进制产物保持兼容。
