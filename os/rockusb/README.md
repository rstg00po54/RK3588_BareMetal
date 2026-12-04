# RockUSB 内部实现分区

本阶段先做机械拆分：`os/rockusb.c` 保留入口、全局状态及公共命令回复接口；下列 `.inc` 按原顺序纳入同一个 C 翻译单元，不是独立链接模块。目的是在实机已验证基线上保留 static 符号、DMA 状态、条件编译和原始执行顺序，避免同时改变接口与硬件时序。

| 文件 | 职责 |
|---|---|
| hardware.inc | MMIO、串口日志、计时、USB 硬件诊断与接管 |
| endpoints.inc | EP0/Bulk 状态、TRB、DMA 守卫、存储状态摘要 |
| performance.inc | 读写性能统计 |
| hotload_commands.inc | 热加载、应用与自更新私有命令 |
| write_test.inc | 受限写入测试命令 |
| bulk_protocol.inc | CBW 分发及 Bulk 事件处理 |
| control_events.inc | EP0 请求、连接、复位恢复及事件轮询 |
| reboot.inc | 系统复位路径 |

后续逐模块建立显式接口及独立 `.c` 编译单元；不把 `.inc` 当成最终架构。当前不修改 `ddr_shell.h`、持久启动容量策略、eMMC 写擦范围或 USB 协议。构建 depfile 自动跟踪 include 文件变化。

迁移前后可用相同预设、相同编译器、相同 LOADER_BUILD_TAG 比较 code471.bin、code472.bin、loader.bin，再做 MaskROM RAM 启动回归。仅源码拼接一致不等于固件已实测。
