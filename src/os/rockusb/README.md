# RockUSB 常驻服务

| 文件 | 职责 |
|---|---|
| service.c | usb_main、运行状态、USB 服务循环与资源占用检查 |
| hardware.c | USB MMIO、接管、硬件诊断 |
| endpoints.c | 端点、TRB、DMA、存储能力回复 |
| control_events.c | EP0、连接、复位与事件轮询 |
| bulk_protocol.c | CBW/CSW 与 Bulk 命令 |
| hotload_commands.c | 应用上传及自更新 |
| statistics.c / performance.c | RockUSB 读写统计 |
| write_test.c | RockUSB 专属写入测试 |
| internal.h | 私有状态及接口 |

通用日志、CPU 基础操作、硬件复位、MMU 测试和 Shell 分发已移出。本轮仍使用单核轮询；Shell 的 USB 命令与资源保护暂时通过 internal.h 访问服务状态。不改变协议、DMA 布局、存储保护、启动地址或初始化时序。需要实机回归。
