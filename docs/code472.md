# CODE472 仅 RAM 冒烟测试

这是替代 CODE472 的载荷，尚非 USB 协议驱动。保留已知可用的 RK3588 DDR v1.18（LPDDR4 1848 MHz）作为 CODE471。不执行原厂 USBPlug、SPL、BL31 或 BL32。Flash 元数据条目仅为兼容 boot_merger。不得将生成的镜像写入 Flash。

在仓库根目录使用 GNU AArch64 工具编译：
```sh
make pack
sudo rkdeveloptool ld
sudo rkdeveloptool db out/rk3588-baremetal-ram-only.bin
```
执行 db 前确认 Maskrom 模式。保持 UART 监控开启（1500000 8N1）。成功测试会输出 CODE472 AARCH64 ENTRY OK、CurrentEL 及 128 字节暂存区读写结果。载荷不使用栈，继承已知可用 DDR 二进制的 UART 时钟、pinmux 与波特率（UART2 0xfeb50000，由本地 U-Boot LubanCat-4 配置确认）。暂存测试并非完整 DRAM 测试，也可能由 Cache 满足。

载荷有意不枚举新 USB 设备。如果 UART 输出标志，USB 消失或 rkdeveloptool 等待 Loader 模式超时属于预期。通过断电/板卡按键重新进入 MaskROM 再测试。载荷不写存储。

参考：
- https://lists.u-boot-project.org/pipermail/u-boot/2025-February/581229.html
- https://bootlin.com/blog/recovery-boot-on-rockchip-socs/
- reference/u-boot/configs/lubancat-4-rk3588s-msata_defconfig
- reference/rkbin/RKBOOT/RK3588MINIALL.ini

尚未验证硬件执行及原厂打包工具与小型自定义载荷的兼容性。必须在目标板上测量 UART 状态和 CPU 入口 EL。后续阶段：C 运行时、UART RX、内存测试，然后是 USB 设备驱动及仅 RAM 的上位机协议。
