# RockUSB 内部实现分区

本阶段先做机械拆分：`src/os/rockusb.c` 保留入口、全局状态及公共命令回复接口；下列 `.inc` 按原顺序纳入同一个 C 翻译单元，不是独立链接模块。目的是在实机已验证基线上保留 static 符号、DMA 状态、条件编译和原始执行顺序，避免同时改变接口与硬件时序。

| 文件 | 职责 |
|---|---|
| hardware.inc | USB MMIO、硬件诊断与接管 |
| endpoints.inc | EP0/Bulk 状态、TRB、DMA 守卫、存储状态摘要 |
| performance.inc | 统计状态、清零与报告调用 |
| hotload_commands.inc | 热加载、应用与自更新私有命令 |
| write_test.inc | 受限写入测试命令 |
| bulk_protocol.inc | CBW 分发及 Bulk 事件处理 |
| control_events.inc | EP0 请求、连接、复位恢复及事件轮询 |
| reboot.c / reboot.h | 独立系统复位模块 |

后续逐模块建立显式接口及独立 `.c` 编译单元；不把 `.inc` 当成最终架构。当前不修改 `ddr_shell.h`、持久启动容量策略、eMMC 写擦范围或 USB 协议。构建 depfile 自动跟踪 include 文件变化。

迁移前后可用相同预设、相同编译器、相同 LOADER_BUILD_TAG 比较 code471.bin、code472.bin、loader.bin，再做 MaskROM RAM 启动回归。仅源码拼接一致不等于固件已实测。

## 独立编译阶段

`log.c` 独立管理 UART 日志状态，`reboot.c` 只依赖运行时访问与日志接口，`performance.c` 接收只读的统计结构体并负责输出。`runtime.h` 复用已有 `loader_platform.h`，保持计数器、屏障和延时算法；热路径计数与 DMA 状态暂留原翻译单元。日志旧短名仅作为 RockUSB 内部兼容别名，不作为外部 API。独立编译改变链接布局，需重新进行 RAM 启动、USB 读与应用回归。复位路径未主动触发。

## OS 应用管理

`src/os/app_manager.c/.h` 独立维护 DAP1 槽、CRC、守卫、运行计数、EL3 调用和常驻显示状态；USB 仍负责热上传校验与延迟执行调度，UART/FAT32 通过显式接口访问应用。eMMC 应用读失败仍使原存储状态失效。保留 ABI、内存地址、写擦窗口及所有已有命令；不引入任意地址写入。

## UART 与只读文件系统

`src/os/shell/shell.c/.h` 独立持有 UART 输入状态和行编辑，回调同步分发命令。`src/os/fs/fat32_service.c/.h` 独立持有 FAT32 挂载和读取状态，使用调用方的存储就绪标志及仲裁回调；保持原始只读、范围、遍历预算和应用校验。RockUSB 特定命令暂保留 `shell_commands.inc`，不将 USB/DMA 全局变量暴露给 Shell。当前仍仅主核轮询，不启动次级核心。
