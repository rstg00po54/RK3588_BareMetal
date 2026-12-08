# RK3588 裸机运行环境

- main.c：OS 总入口；初始化计时器、存储、应用和可降级的 USB 服务，轮询并分发内核消息。
- arch/arm64：CPU 入口、计数器初始化、屏障。
- kernel：系统状态、消息邮箱、重启、应用管理、链接布局。
- mmu：页表及受控实验。
- log：运行期 UART 日志。
- shell：串口输入及通用命令。
- rockusb：USB 协议和服务状态，公开 service.h；USB 专属 Shell 命令也在该目录。
- fs：FAT32 文件系统。

入口 entry.S 直接调用 os_main；USB 只提供 init/poll/stop 接口。USB 重启、应用运行、热更新在 CSW 完成后发布内核消息，串口重启和运行应用使用同一邮箱。内核负责实际重启、应用运行、跳转；USB 负责释放 DMA 和确认暂存镜像。邮箱仅支持当前主核，尚无 SMP 同步。共享 eMMC 实现位于 drivers/storage/emmc/service.c，存储就绪状态归 kernel/system.c。USB 无法停机确认时仍停止 OS，避免使用可能仍被 DMA 访问的内存。默认启用 RockUSB。可用独立构建目录 `cmake -S . -B build/os-no-usb -DOS_ROCKUSB=OFF`，再构建 `os-firmware`。关闭后不链接 OS USB 控制器及协议实现，仅保留无硬件操作的服务适配；Loader 的 USB 下载不受影响。USB 初始化失败且 DMA 安全时继续 UART。需实机验证。
