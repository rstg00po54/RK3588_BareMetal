# DDR 冷启动逆向：阶段 2

## v0.9 目标板验证，528 MHz

- FD8D8118 = 0023FFFF
- FD8D8120 = 0023FFFF
- FD8D8184 = 00000000
- MEMTEST scratch 0x44C0, 4096 bytes, 38 patterns, PASS.
- 尚无全容量或保持验证。

## DDRPHY PLL 配置

原厂 v1.18 二进制，文件偏移，直接指令解码。
0x17bc 函数在 0x8a44 被调用。参数为描述符、通道、PLL 选择器、类似目标频率的值；精确输入单位及小数分支语义尚未完全追踪。基址从通道描述符 +0x10 读取（0x19f8, 0x1a98, 0x1ae0）。A/B 寄存器 Bank 相隔 0x20，不要与 CPU APLL 混淆。

候选整数 A 路径（0x1a90..0x1abc 后接 0x1a2c..0x1a5c）：
- CON0 <- 80008000 (0x1aa0)
- CON1 <- 20002000 (0x1aa8)
- CON0 <- 03ff0000 | M (0x18c4, 0x1ab0)
- CON1 <- 01ff0000 | P | (S << 6) (0x18c8/0x18cc/0x1a94/0x1ab4)
- CON2 <- ffff0000 (0x1ab8)
- CON1 <- 20000000 (0x1a38)
- 通过 0x105fc 延时 1 us（0x1a40）
- 读取 CON6（0x1a48），以 TBNZ 检查 bit15（0x1a4c）；最多 1000 次读取，原厂超时退出循环而不报告。
- CON0 <- 80000000 (0x1a5c)。

B Bank 类似偏移 0x20,24,28,38，位于 0x1ad0..0x1b4c。
一些分支还写 CON3/4 小数配置，尚未实现。原厂函数在 0x18f0 临时写全局 CRU +0x594 = 00c00040，并在 0x1a60..0x1a70 恢复选定位。独立辅助函数不含这一外部时钟路由前提。
0x8a78 向通道 PHY_CRU+0xa00 写 00160016，延时 10 us，随后 0x8a9c 写 00100000、0x8ad4 写 00040000、0x8b04 写 00020000、0x8b44 写 00020002；中间全局 CRU 写入及调用仍待解码。这些是部分观测，不是可用复位方案。

528 MHz 观测 M=88,P=1,S=2。四个快照均有 CON6 bit15 置位。频率回读与 528 MHz 配置一致，未直接测量时钟。

## 独立实现

boot/ddr_cold/cold_steps.h 与 cold_steps.c 提供两个依赖注入 MMIO 和延时的独立步骤。OpenBoot 无调用者，无 CODE471 入口或真实 MMIO 后端。PLL 函数特意命名为 pll_integer_fragment：缺少周边 mux/复位设置。
超时返回错误而不继续，失败会留下部分硬件状态（重试前需要冷复位）。主机模拟检查访问顺序、掩码及超时，不模拟硬件，也不证明可安全实机使用。未修改现有 Loader。
运行：cc -std=c11 -Wall -Wextra -Werror boot/ddr_cold/cold_steps.c boot/ddr_cold/test_cold_steps.c -o /tmp/ddr-cold-test && /tmp/ddr-cold-test
