# DDR 冷启动修正：v0.5.2 实验

独立 SRAM 冷启动预检：OS_REG2..5 为零，四通道 PLL A/B CON0=8073，CON1=1。PMU2 idle ACK0=F023FFFF，idle ST0=0023FFFF。

v0.5.2 无条件尝试函数 0xced0。首次写入 FD8D8110=F000F000 完成。ACK0 在写入前已为高；ST0 保持 0023FFFF，实验停止。未执行后续电源门控写入或 PLL/PHY/CTL 配置。

通过 AArch64 反汇编重新核对精确原厂 v1.18 二进制（SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076）：
```
9a2c ldr x0,[x19]
9a30 add x0,x0,#0x10,lsl #12
9a34 ldr w0,[x0,#0x14]
9a38 tst x0,#7
9a3c b.eq 0x9a54
9a40..9a48 print "pd/pu vd_ddr"
9a4c mov x0,x19
9a50 bl 0xced0
9a54 ... configuration preparation
```
分支检查 F7010014 的 DDRCTL0 STAT[2:0]。PMU 序列是条件性的，不是通用冷初始化前提。模式为零时跳过。不得在正在运行的 DDR 系统上重放。
旧 phase1/2 独立辅助函数仅作历史记录，不是有效冷启动方案。

寄存器名称与 ARM Trusted Firmware plat/rockchip/rk3588/drivers/pmu/pmu.h 核对：
PMU base FD8D0000; PMU2_BUS_IDLE_SFTCON(1)=8110,
BUS_IDLE_ACK(0)=8118, BUS_IDLE_ST(0)=8120, PWR_GATE_SFTCON(2)=8154,
VOL_GATE_CON(2)=8160, PWR_GATE_ST(1)=8184.
BUS_ID_MSCH0..3=28..31; PD_DDR01/23=32/33.

v0.5.3 从 Shell 移除该写入实验。ddrstage0 先读取 STAT，仅在低位为零时采样 PMU 寄存器。无响应总线仍可能挂起；每次加载前打印 UART 地址线索。0x9a54 后的冷启动路径准备配置，在 0x9c18 以 w3=528 调用 0x6dc4。完整时钟/复位及时序前提尚未重建。
