# RockUSB 独立编译模块

原 .inc 分区已迁移为独立 C 翻译单元，各模块通过 internal.h 使用显式内部接口，保留私有 static 函数。CMake 使用 target_sources 编译，不再文本包含实现文件。

| 文件 | 职责 |
|---|---|
| ../rockusb.c | 现有 CODE472 入口、共享运行状态、热加载检查与回复 |
| hardware.c | USB MMIO、接管、硬件诊断 |
| endpoints.c | 端点/TRB/DMA、存储状态 |
| control_events.c | EP0 请求、连接、复位、事件轮询 |
| bulk_protocol.c | CBW/CSW、Bulk 命令及事件处理 |
| hotload_commands.c | 应用上传、热加载及自更新命令 |
| write_test.c | 受限写入测试 |
| statistics.c | 读写统计状态 |
| performance.c | 统计输出 |
| shell_commands.c | UART Shell 命令分发 |
| log.c / reboot.c | UART 日志与复位 |
| internal.h | 私有共享状态声明、硬件布局、跨模块函数接口 |

本阶段只变更编译边界和内部链接性，保留单核轮询模型、所有分支及错误处理、DMA 固定布局、USB 协议、存储保护与 ABI。共享状态仍由原运行入口持有，不是多核安全接口。后续可按所有权进一步封装状态并将 OS 初始化与 USB 服务循环解耦。本阶段不改变 OS 启动顺序。链接布局和函数调用开销可能改变，须进行 MaskROM RAM 启动、USB 枚举、读/应用/串口回归，不直接写入持久启动槽。
