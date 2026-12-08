# RockUSB 常驻服务

## 目录与职责

| 文件 | 职责 |
|---|---|
| service.c / service.h | 服务初始化、启动、轮询、停止；OS 公共接口 |
| transport.c | 驱动适配、端点资源、TRB/DMA、传输缓冲区及保护 |
| control.c | USB 枚举、EP0 状态机、事件分发 |
| bulk.c | BOT 状态机、CBW/CSW、数据应答、所有 RockUSB 命令 |
| codec.c / codec.h | BOT 编解码、SETUP 解析、USB 描述符；独立主机测试 |
| diagnostics.c | USB 专属 Shell 命令、控制器诊断及性能统计 |
| internal.h | 模块私有状态和接口 |

## 主调用关系

```text
os_main()
└── service.c
    │
    ├── control.c
    │   ├── codec.c
    │   ├── transport.c
    │   └── bulk.c
    │       ├── codec.c
    │       ├── transport.c
    │       └── Kernel / eMMC
    │
    └── transport.c
        └── USB Driver
```

这是主要调用路径，不是严格无环的依赖图。服务生命周期也调用 bulk.c 的上传校验，control.c 的恢复流程查询 Bulk 状态；诊断模块是旁路，统计数据由正常传输流程提供。内核在 CSW 完成后消费消息，并通过 service.h 请求释放 USB DMA 或恢复 Bulk 接收。

硬件层位于 `src/drivers/usb/`，不依赖 RockUSB 私有状态、BOT、eMMC 或 OS 日志：

- rk3588_usb2_hw.c/h：USB2 时钟、PHY、控制器初始化。
- rk3588_dwc3.c/h：OTG0 寄存器访问、超时等待、控制器停止及复位。
- dwc3_ep.c/h：端点命令、TRB 编码、STARTTRANSFER 及 ENDTRANSFER。

保留现行硬件初始化、VID/PID、协议状态值、DMA 布局、屏障、传输尺寸和保护条件；EP0 历史数字后缀改为明确的名称。BOT 和描述符测试共同编译 codec.c。需要编译与实机回归。
