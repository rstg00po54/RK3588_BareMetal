# RK3588 裸机运行环境

| 目录 | 职责 |
|---|---|
| arch/arm64 | CPU 入口、计数器、屏障、CPU 基础操作 |
| kernel | 硬件复位、应用管理、链接布局 |
| log | 运行期 UART 日志输出 |
| mmu | 页表构建、受控 MMU/Cache 汇编探针、C 诊断逻辑 |
| rockusb | USB 协议、服务循环与专属统计 |
| shell | UART 输入、命令分发与服务资源检查 |
| fs | FAT32 文件系统服务 |

共享 eMMC 实现位于 `src/drivers/storage/emmc/service.c`，按原配置分别构建 PIO Loader 和 ADMA2 OS。入口仍由 arch/arm64/entry.S 调用 rockusb/service.c 的 usb_main；本轮不更改启动/运行模型，不预创建空的 SMP/IRQ 模块。MMU 测试的服务忙检查仍在 Shell，MMU 模块不直接依赖 USB 私有状态。日志目前仍是单核输出，后续 SMP 需独立处理同步。Shell 命令分发仍通过 RockUSB 内部接口访问服务状态；USB 服务与系统初始化尚未解耦。

USB 分层：`src/drivers/usb/` 只放 PHY、DWC3 寄存器与端点驱动；`rockusb/` 放 USB 描述符、BOT 及 RockUSB 协议、服务状态与驱动适配，具体见 [RockUSB 说明](rockusb/README.md)。
