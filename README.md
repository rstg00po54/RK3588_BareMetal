# RK3588 裸机开发

面向 Rockchip RK3588/RK3588S 的独立裸机系统与 Bootloader。

## 开发路线

- MaskROM 与 USB 下载
- SRAM 程序执行
- ARM64 启动
- UART 与时钟
- DDR 初始化
- 异常级别
- MMU 与 Cache
- GICv3 与定时器
- SMP 多核
- 内核与 Shell
- 外设驱动

## 当前进展

自研 DDR1848 初始化已在当前 RK3588S 板卡上通过 DDR 读写、C 程序执行、BootROM 交接及原厂 USBPlug 集成测试。详见 [DDR1848 实机验证记录](boot/ddr1848/README.md)。
