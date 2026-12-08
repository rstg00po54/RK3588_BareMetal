# rkboot 自研主机工具（历史记录与当前入口）

当前统一 Loader 的 USB 标识与操作流程以仓库根 README 为准：MASKROM `2207:350b`、LOADER `1209:000e`、OS `1209:000f`（后两组仅限私人测试）。以下旧 CODE471/CODE472 示例属于历史记录。

当前统一 Loader 分支：`boot loader.bin`、`run os.bin`、`run-emmc` 都不等待执行后的 USB 枚举；使用 `ls` 独立查看 MASKROM / LOADER / OS；`wait [maskrom|loader|os|any] [秒]` 独立等待唯一设备枚举并可打开（默认 any、60 秒，成功返回 0，超时或错误返回 1，不发送协议请求），实际执行由 UART 或后续查询确认。`boot` 与 `run` 使用 KB/百分比下载进度。下文旧 CODE471/CODE472、双镜像及等待枚举内容是历史记录，当前启动流程以仓库根 README 为准。

当前 `flash-loader loader.img` / `flash-os os.img` 默认实际固化，`--check` 只预检，旧 `--yes` 仍兼容。普通 write/erase 的参数不变。

当前为 Linux / Windows C11/libusb-1.0 版本，独立编译，不依赖 rkdeveloptool 的源码、程序或 Python。只连接唯一的自研 V9+ Loader，检查 USB 描述符及接口。新增 MaskROM 下载、CODE472 热更新；新增应用上传、MIPI 入口与 USB Shell；Windows 使用 MSYS2 UCRT64 原生编译，USB 连接仍需实机验证；详见 [Windows开发与USB连接](../../../docs/使用手册/Windows开发与USB连接.md)。

```sh
sudo apt install libusb-1.0-0-dev libreadline-dev pkg-config
cmake -S src/host/rkboot -B build/rkboot
cmake --build build/rkboot -j
(cd build/rkboot && ctest --output-on-failure)
sudo build/rkboot/rkboot ls
sudo build/rkboot/rkboot info
sudo build/rkboot/rkboot verify-zero 0 128
sudo build/rkboot/rkboot verify-zero 61472640 128
```

read LBA 扇区数 文件：不覆盖已有文件。write LBA 文件 --yes：原始镜像必须为512字节整数倍，逐请求读回比较。erase LBA 扇区数 --yes / erase-all --yes：按实际擦除组检查对齐，单请求最多32768扇区，不自动扩大或重试。仅在设备端显式启用相应范围时可写擦。失败后可能已有部分操作完成；先检查 UART。普通擦除不是安全销毁。初版已在 GNU 9.4/libusb 1.0.23 编译并实机验证：ls/info、整盘擦除后的首中尾抽样全零、64KiB 写入及自动读回、独立读取与 cmp 均通过。自研单组 erase 已实测通过，erase-all 尚未实测；抽样不代表全盘读回。

原始 RockUSB 命令编码、大小端、CSW、容量边界及显式写擦参数单独实现；保留现有 Python 启动/热更新脚本作为回退路径。

## RAM 启动和热更新（实机通过）

```sh
./build/rkboot/rkboot selftest
sudo build/rkboot/rkboot hotload build/flash/bin/code472.bin --run
sudo build/rkboot/rkboot info
# 仅在已进入 MaskROM 时：
sudo build/rkboot/rkboot boot build/flash/bin/code471.bin build/flash/bin/code472.bin
```

boot 复用已实测的控制传输顺序和 CRC16/CRC32，校验 DDRUSBN1 签名，等待 Loader 枚举。不写 Flash。hotload 复用 D0/D1/D2/D4/D3，校验完整上传状态、CRC 和目标地址，只有 --run 才执行。热更新 ACK 不代表新 Loader 已就绪，使用 info 和串口验证。失败不自动重试。标准 CRC 测试向量与实机启动、热更新均已通过。

## 实机记录与应用工具

df2ea91 实机编译、selftest、C hotload、单组 erase + verify-zero、C boot、eMMC 查询均通过。新增 app、mipi、shell 命令；ccc40cb 已实测 hello 上传并运行两次返回 0，USB Shell 查询及交互通过，MIPI 待回归：

```sh
sudo build/rkboot/rkboot app build/flash/bin/hello.bin --run
sudo build/rkboot/rkboot shell apps
sudo build/rkboot/rkboot mipi build/flash/bin/mipi.bin --run
sudo build/rkboot/rkboot shell
```

MIPI 仍仅允许冷状态初始化一次；新版 RUN ACK 后通过一次状态查询等待应用完成，并检查运行计数与返回值；串口仍用于详细日志。触摸驱动不在此提交中。

## Shell 交互与统一构建

GNU Readline 支持历史、方向键、Tab 补全。支持括号粘贴的终端中，在空提示符粘贴多行时捕获整段并按顺序逐条显示执行，失败即停止；单行仍须回车。非括号粘贴终端可能仍提前回显。管道输入也逐条打印执行。RUN 后发一次有界状态查询，不重发 RUN；各 USB 阶段最多等待60秒，失败立即结束队列。Ctrl+C 为 Readline 默认中断，不代表板端应用已停止。

可使用根目录 CMake 的 `-DRKBOOT_HOST=ON` 同时编译固件和主机工具，主机产物在 `build/<配置>/host/rkboot/rkboot`；独立构建方式继续有效。未迁移的 Python 工具保留供诊断、构建和恢复，不再作为推荐日常操作入口。

65ce3c3 实机记录：GNU Readline 8.0、GCC 9.4 编译成功；一次粘贴 help/version/status/apps/run app/run app/apps/exit，逐条显示并执行，应用运行计数由4增至6，两次返回0，正常退出。方向键、Tab、统一根目录构建及 MIPI 主机命令仍待专项验证。

## MIPI 上位机回归

65ce3c3 实机：rkboot mipi 上传9728字节、CRC32=60e8f42e，运行计数1、返回0。UART 显示 power_and_clocks、panel_gpio、host_phy、video_start、framebuffer、cleanup 全部通过，面板 power mode=0x9d。第二次运行被冷状态保护拒绝，属预期行为；新增明确提示，未改变板端策略。实际屏幕显示效果仍由板卡操作者确认。方向键、Tab、统一构建及自研 erase-all 尚未单独验证。触摸驱动未改动。

### Loader 自更新（实验）

仅设备显式启用 LOADER_SELF_UPDATE 时可用：`rkboot update-loader CODE472.bin old-slot.bin --yes`。输入原始 CODE472，不是 RLB1 或 IDB；必须使用不存在的备份路径，先备份 LBA2048..2176，再上传 CRC32 验证、固定槽正文和头分别写入读回，最后主机独立比较。不会自动重启，不是 A/B 原子更新；断电可能需 MaskROM 恢复。详见 [自更新手册](../../../docs/使用手册/固件自更新.md)。

### MaskROM 单镜像（实验）

LOADER_SINGLE_IMAGE=ON 时生成 bin/loader.bin，使用 `rkboot boot loader.bin`。上位机先校验固定偏移 RLB1，再一次性通过 BootROM 发送；不进行中间 EP0 上传。仅下载到 RAM，不是 IDB 或 eMMC payload。保留双文件 boot 救援命令。详见 [单镜像启动](../../../docs/使用手册/MaskROM单镜像启动.md)。

日常开发可在仓库根目录使用 `cmake --preset daily` 和 `cmake --build --preset daily -j` 构建主机工具及 CODE472；新工具位于 build/daily/host/rkboot/rkboot。正常 eMMC 启动后使用 update-loader，不调用 boot。详见 [日常开发手册](../../../docs/使用手册/日常开发与实测记录.md)。
