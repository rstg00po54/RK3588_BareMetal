# RockUSB 常驻服务

硬件层位于 `src/drivers/usb/`，不依赖 RockUSB 私有状态、BOT、eMMC 或 OS 日志。
- rk3588_usb2_hw.c/h：USB2 时钟、PHY、控制器初始化序列。
- rk3588_dwc3.c/h：OTG0 寄存器访问、屏障、超时等待、控制器停止及复位。
- dwc3_ep.c/h：端点命令、TRB 编码、STARTTRANSFER 提交及 ENDTRANSFER。

服务层位于本目录：

| 文件 | 职责 |
|---|---|
| service.c / service.h | USB 初始化、单次轮询、状态查询及安全停止 |
| controller_adapter.c | 驱动回调适配、日志与硬件快照、板级 DMA 权限实验 |
| transport.c | 端点资源跟踪、协议缓冲区分配/保护、Bulk 传输策略 |
| control_events.c | EP0、枚举、连接、复位与事件分发 |
| usb_descriptors.c/h | OS 专属 VID/PID、接口及 USB 描述符 |
| usb_bot.c/h | CBW/CSW 线格式编解码 |
| bulk_protocol.c | BOT 状态机与 RockUSB 命令 |
| hotload_commands.c | 应用上传及自更新 |
| statistics.c / performance.c | RockUSB 读写统计 |
| write_test.c | RockUSB 专属写入测试 |
| internal.h | 私有状态及接口 |

底层驱动不解释 CBW/CSW，不访问 eMMC 或应用管理状态。服务层保留固定 DMA 缓冲区所有权、协议检查和事件环消费策略。TRB 提交通过驱动 API，屏障与 STARTTRANSFER 的顺序保持不变。

OS 入口已迁至 src/os/main.c；CSW 完成后投递内核消息，USB 不再直接运行应用、重启或跳转镜像。USB 专属 Shell 命令位于 shell_commands.c。当前消息邮箱仅单核，支持 OS_ROCKUSB=OFF 的独立 OS 构建；硬件启动顺序、VID/PID、协议状态机、传输尺寸和保护条件保持原设计。需要编译和实机回归。主机模型的 BOT、描述符、DWC3 测试路径已更新。
