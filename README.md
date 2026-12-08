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

## 正式构建与 RAM 救援

统一 Loader 开发分支（2026-12-08，ef4f183 已通过 MaskROM → 独立 Loader → USB RAM OS 实机验证）：SRAM Loader 与 DDR OS 独立编译，不自动运行 OS。两种 BootROM 来源都执行相同 loader.bin。只在显式命令后运行 OS。

```bash
sudo apt install libusb-1.0-0-dev libreadline-dev pkg-config
cmake --preset ddr
cmake --build build/preset-ddr -j
ctest --test-dir build/preset-ddr --output-on-failure
# MaskROM：仅下载 Loader，不等待重新枚举
sudo build/preset-ddr/host/rkboot/rkboot boot build/preset-ddr/bin/loader.bin
# 另行发送 OS，不写 eMMC；不等待 OS 重新枚举
sudo build/preset-ddr/host/rkboot/rkboot run build/preset-ddr/bin/os.bin
# 或在命令模式手动从 eMMC LBA2048 启动已有 RLB1
sudo build/preset-ddr/host/rkboot/rkboot run-emmc
```

`boot`、`run` 和 `run-emmc` 在传输或启动请求结束后退出，不等待下一阶段 USB 枚举。`ls` 独立显示 MASKROM / LOADER / OS（无法匹配则 UNKNOWN）；`wait [maskrom|loader|os|any] [秒]` 独立等待唯一设备枚举并可打开（默认 any、60 秒，成功返回 0，超时或错误返回 1，不发送协议请求），实际运行结果由 UART 或后续查询确认。启动前的设备连接、协议 ACK 和写盘读回验证仍保留。

当前 USB 身份：MASKROM `2207:350b`、LOADER `1209:000e`、OS `1209:000f`。后两组是 pid.codes 私人测试 PID（非全局唯一，不用于对外分发或量产），统一定义在 `src/include/usb_identity.h`。升级时同时重建 Loader、OS 和 rkboot，按各自 ID 绑定 WinUSB；旧的 `tools/direct-boot.py` 等历史 DDRUSBN1 救援流程仍针对旧固件，不用于当前统一 Loader。新身份不兼容依赖原厂 VID/PID 的工具。

四个核心产物：loader.bin、os.bin、loader.img（RKNS，LBA64）、os.img（RLB1，LBA2048）。

SRAM Loader 增加 UART2 Shell（沿用现有串口 1500000 8N1 配置）。进入命令模式后显示 `loader> `，支持 `help`、`info`、`emmc`、`boot` / `run-emmc`、`cancel`、`version`。USB 命令协议保持不变；串口 `boot` 显式读取并校验 LBA2048 的 OS，成功才进入 OS Shell。USB 暂存镜像必须先完成或显式 cancel；部分写入或错误时拒绝串口存储操作。串口不提供写盘命令。UART Shell 代码待编译及实机验证。
当前 EP0 V2 采用 DDR staging 上限，保留原 512B 分块协议；新增 ULF3 扩展。Bulk 尚未实现。固化支持 SRAM Loader（EP0）和 OS（Bulk）；verify-ram 仅在 Loader 使用。固化命令默认写入（先预检）：
```bash
sudo host/rkboot/rkboot verify-ram bin/os.bin
sudo host/rkboot/rkboot flash-loader bin/loader.img
sudo host/rkboot/rkboot flash-os bin/os.img
```
预检校验完整镜像、RKNS 双 SHA256 或 RLB1 CRC、eMMC 用户区和容量，并读取目标首尾扇区；不修改存储。实际固化默认执行写入和读回校验；仅预检时追加 `--check`，旧脚本的 `--yes` 仍兼容。无需任何编译权限选项。两个固件镜像使用固定布局；普通 OS read/write/erase 支持整个 eMMC 用户区，保留容量、对齐、硬件保护和读回校验。Loader LBA64 起最大 1028 扇区，OS 从 LBA2048 开始，最大镜像为 512 字节 RLB1 头 + LM_DDR_IMAGE_MAX（由 DDR 运行、暂存及存储布局共同决定）。不再采用历史 64 KiB 固化限制。Loader 逐扇区 CMD24/CMD17 写入读回，OS 使用 Bulk 分批写入并读回；两者均最后提交头部魔数扇区；掉电不是原子更新，失败不自动重试。PIO 写入和 eMMC 冷启动仍需实机验证。新存储路径仍需实机回归；不要把 RAM 原始 .bin 当成固化 .img。

## 工程目录

正式源码统一放在 `src/`，根目录只保留构建入口、文档、工具及归档。

- `src/drivers/ddr/`：DDR 核心、训练、物理访问与原厂对照测试。
- `src/loader/`：一级启动程序（原 CODE471），负责 SRAM 入口、DDR 训练、加载 OS；`usb_download.c` 处理启动下载。
- `src/os/`：裸机运行环境（原 CODE472），按 arch/arm64、kernel、mmu、log、shell、fs、rockusb 分模块；`rockusb/service.c` 处理运行期 USB 服务；共享 eMMC 实现在 drivers/storage/emmc/service.c。尚不是完整的通用操作系统。

当前正式构建使用 `loader.bin`、`os.bin`、`loader.img`、`os.img`，不再生成旧版 code471/code472 名称。完成配置后可用 `cmake --build <构建目录> --target loader-firmware` 或 `os-firmware` 单独构建对应阶段。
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

## 构建组织

[固件组成说明：每个生成文件对应哪些源码、启动流程及查询命令](docs/使用手册/固件组成说明.md)。

正式固件使用 `cmake/aarch64-toolchain.cmake` 选择 GNU AArch64 工具链；各目录通过 `add_subdirectory` 声明自己的 CMake target。编译、头文件依赖、链接由 CMake 管理，不再手工生成和排序 .o 文件。公共编译配置与二进制检查在 `cmake/Firmware.cmake`，镜像打包在 `src/loader/Images.cmake`，存储权限及 OS 配置分别位于对应模块的 Config.cmake。OS 固定 HS200、ADMA2、多扇区读取；普通读写擦和固化默认启用，不再提供 LOADER_COLD_RW_TEST、LOADER_SELF_UPDATE、LOADER_FLASH_WRITE 用户配置开关。历史私有诊断命令仍使用自己的测试范围，不限制普通 LBA I/O。启动期 eMMC PIO 配置独立，不使用 OS 的高速或写擦宏。旧 EMMC_* 速度、测试窗口与优化实验选项不再生效，需复现实验时使用历史 worktree。

rkboot 通过独立的原生 CMake 子构建生成，仍位于 `build/<配置>/host/rkboot/rkboot`；可以直接配置 `cmake -S src/host/rkboot -B build/host-only` 单独构建主机工具。根 CTest 继续提供六项主机测试。

**从旧版迁移时必须使用新的构建目录或删除旧构建缓存**，因为原工程使用 NONE/native 编译器，现改为 AArch64 C/ASM。产物名称和链接脚本保留，目标与对象布局改变，须重新验证 RAM 启动、应用和存储；不承诺二进制逐字节相同。历史实验详见 docs/历史记录 与归档基线。

### 串口启动计时

Loader 的计数器初始化成功后，以及 eMMC、USB、OS 的运行日志，使用同一 24 MHz 物理计数器输出 `[秒.毫秒]` 前缀。它表示计数器时间而非真实日期，也不保证从上电精确归零；计数器在 Loader→OS 交接时不人为清零。最早的启动 banner、异常汇编输出、Shell 提示符及输入回显不添加前缀。可对照 USB RUN / CONFIGURED、eMMC 读取开始/完成、OS 存储初始化和主机 wait 日志定位耗时。主机和板端的时间原点不同，应比较时间差或用同一台电脑给串口接收打时间戳。

默认 UART 日志为 info：显示 DDR、USB 等待主机/总线复位/配置、eMMC 读取及 OS 就绪等关键节点，保留时间戳与故障诊断。Loader 和 OS 串口 Shell 均支持 `log info` / `log debug` / `log status`；若需从最早启动就显示寄存器、训练步骤和 USB SETUP 调试日志，配置 `-DLOADER_VERBOSE_LOG=ON` 后重新构建固件（默认 OFF）。不改变 USB 或存储协议、校验及初始化延时。

OS 模块布局与依赖边界见 [src/os/README.md](src/os/README.md)。
