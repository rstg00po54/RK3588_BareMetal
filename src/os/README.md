# RK3588 裸机运行环境

- main.c：OS 总入口；初始化计时器、存储、应用和可降级的 USB 服务，轮询并分发内核消息。
- arch/arm64：CPU 入口、计数器初始化、屏障。
- kernel：系统状态、消息邮箱、重启、应用管理、链接布局。
- mmu：页表及受控实验。
- log：运行期 UART 日志。
- shell：串口输入及通用命令。
- rockusb：USB 协议和服务状态，公开 service.h；USB 专属 Shell 命令也在该目录。
- fs：FAT32 文件系统。

入口 entry.S 直接调用 os_main；USB 只提供 init/poll/stop 接口。USB 重启、应用运行、热更新在 CSW 完成后发布内核消息，串口重启和运行应用使用同一邮箱。内核负责实际重启、应用运行、跳转；USB 负责释放 DMA 和确认暂存镜像。邮箱仅支持当前主核，尚无 SMP 同步。共享 eMMC 实现位于 drivers/storage/emmc/service.c，存储就绪状态归 kernel/system.c。USB 无法停机确认时仍停止 OS，避免使用可能仍被 DMA 访问的内存。RockUSB 保留唯一正式实现，不提供重复的空实现或独立禁用构建。USB 初始化失败且 DMA 安全时继续 UART。需实机验证。

## SMP 冷启动实机基线

2026-12-09，RK3588S，提交 `c21715f3`：
EL3、MMU/DCache 关闭。冷态 PMU2_CLUSTER_ST=0x0f087800，
SYSGRF_SOC_STATUS3=0xf00e，两个 BIGCORE reset=0x330。
解除 A76 复位后 WFE=0xfe，复位读回均为 0；SRAM 邮箱 + SEV
释放七个从核，online mask=0xff，七个从核的 MPIDR、MIDR、EL3
和独立求和均通过。A55 MIDR=0x412fd050，A76 MIDR=0x414fd0b0。
主核 Shell 返回正常。USB/eMMC 在释放之后的功能与长期稳定性尚需验证。

后续实验增加 `smp test`：CPU0 和七个从核执行相同的 100000 次
汇编循环，分别检查结果与任务序号；可重复执行。该 worker 版本待实机验证。
启动后禁止热跳转、应用运行及 Shell MMU 实验，升级前物理复位。
当前未实现从核电源关闭、GIC IPI、通用调度或 Cache 一致性测试。

2026-12-09，提交 `9d44fd00` 实机三轮 worker 测试全部 8/8 PASS。
A55 约 48000 个 24 MHz 计数器 tick（2 ms），A76 约 11400280 tick
（475 ms）；大核异常慢，不能据此判定主频。新增 `smp clocks` 只读
CRU/PLL/PVTPLL 快照，`smp icache` 临时启用每核本地指令缓存后执行同一
任务，再恢复原 SCTLR。MMU/DCache 不变，未调整 CPU 电压及频率。
新增诊断待编译与实机验证。

2026-12-09，提交 `7ab432b1` 实机：两组 A76 CLKSEL0=0x0102，
CLKSEL1=0x5f81，MODE=0，正常路径 XIN，两个 core divider 均为 2。
A76 无 ICache 约 467.24 ms，临时启用 ICache 约 125.06 ms，恢复后
约 467.24 ms，八核结果全部正确。尚未改变 CPU 时钟、电压或 PLL。
新增 `smp diag` 单条命令执行启动（如未启动）、时钟快照及三轮对比。
UART Shell 增加 1024 字节 RX 队列、10 ms 粘贴收集窗口、日志 TX
期间 RX 收集和溢出丢弃；过滤 ANSI 方向键及 bracketed paste 边界。
该修改待实机验证。仍为轮询 UART，长时间无日志的阻塞操作期间不保证
无损接收；终端若未发送换行，固件也不能可靠恢复原命令。

2026-12-09，`cd220c14` 实机 smp diag 一条命令完成，三轮 8/8 PASS；
大核耗时和时钟状态重复确认。新增 `smp speed`：核对 GPLL 正常模式、
锁定和整数频率（600–1600 MHz），要求已验证 XIN 时钟布局且从核 WFE，
先设置两组 A76 core divider=8、GPLL predivider=1，再选择 GPLL；
执行原 ICache 和临时 ICache 任务后，在从核空闲时先恢复 XIN，再恢复
原分频字段并重测。目标 75–200 MHz（若 GPLL=1188 MHz 则 148.5 MHz）。
不改 PLL、PMIC、A55/DSU 或 DDR。异常时停止试验并要求物理复位；
未确认从核空闲则不尝试动态恢复。新增试验待编译和实机验证。

实机 `186d777`：GPLL MODE=0x104、M=198、P=2、S=2、K=0、LOCK=1，
计算为 594 MHz；原 600 MHz 下限导致试验提前拒绝，未写任何时钟字段。
修正允许整数 GPLL 范围为 400–1600 MHz，<=800 MHz 选 /4，否则 /8，
目标 100–200 MHz；本板目标 148.5 MHz。分开报告 GPLL 与 worker idle
拒绝原因。保持原有回读、恢复与物理复位保护。

实机 `0b133ac7`：594 MHz GPLL /4，A76 148.5 MHz 推导值，
CLKSEL0=0x0340、CLKSEL1=0x5f83；无 ICache 1773504 tick（73.90 ms），
临时 ICache 242633 tick（10.11 ms），恢复 XIN 后约 474 ms。
每轮八核均通过，两个时钟组读回恢复 0x0102/0x5f81。
新版本 smp speed 先重复该阶段并恢复，然后仅在 GPLL 仍为 594 MHz
时测试 /2（297 MHz），每阶段均检查 worker 空闲、读回、计算及恢复。
第二阶段尚未实机验证；无电压控制，暂不尝试更高频率。

实机 `a18a935`：两阶段时钟测试 148.5/297 MHz，六轮 8/8 PASS；
148.5 MHz 无/有 ICache 1737408/242624 tick，297 MHz 1334376/121361 tick，
两次 XIN 恢复与基线重测均通过。新增 `smp stack`：七个从核各自使用
4 KiB BSS 栈（上下各 64 字节 guard），CPU0 保留原栈；两轮 256 项
C 求和，检查每核结果、嵌套调用 SP、局部数组范围及 guard。
新增代码待编译和实机验证，不改变时钟、MMU、DCache、GIC 或 PMIC。

实机 `3980d5b`：两轮 C 任务均 8/8 PASS，七个从核 STACK PASS；
外层 SP 0x03019f30 至 0x0301ff30，逐核间隔 4 KiB；内层 SP 比外层低 16B。
新增 `smp jobs`：CPU0 使用目标掩码、注册函数编号及每核参数同步分发，
分别测试 0x02、0x54、0xa8、0xfe；未选中 mailbox 序号应不变，
每核独立序号允许跳过全局批次，随后回归全核 C 栈测试。新增待实机验证。
仍为单主核同步分发，无抢占、通用队列、IPI 或共享数据缓存一致性保证。

实机 `7267cd7`：目标 0x02/0x54/0xa8/0xfe 全部 PASS，未选中序号不变；
随后两轮全核 C 栈回归均 PASS。新增 `smp async`：CPU0 为每个从核维护
4 项等待队列及一个在途任务，预置每核 3 项共 21 项（汇编求和、C 求和、平方和）。
Shell 提交后返回，OS 主循环调用非阻塞 poll 分发并回收，验证结果、guard、
C 栈及每核完成数；`smp async status` 读取状态。同步测试及调频在异步运行中拒绝。
超时或错误停止分发，要求物理复位。尚未编译/实机验证；无抢占、GIC、Cache 更改，
仍为 CPU0 单生产者单管理者，不是对等多核调度器。

实机 `6506f11`：异步队列 21/21 PASS，17175209 tick（715.63 ms），
主循环 pending poll 31155 次，提交后先返回 Shell。新增 `smp submit <1-7>
<sum|csum|square> <n>`，支持独立手动任务及运行中追加（自测期间拒绝）。
每核 4 个等待项，满队列明确拒绝；sum 1–100000，C 任务 1–1024。
结果按 CPU 打印，status 保留最近完成任务；新会话重置统计，保留原 21 项自测。
仍为 CPU0 单生产者；尚未编译或实机验证。

实机 `0826515`：`smp submit 4 sum 100000`，CPU4 返回 5000450000，
17061455 tick（710.89 ms），主循环 pending poll 33005，手动任务 PASS。
新增 `smp mmu`：使用现有 4 页 EL3 identity map 和每核独立 64B scratch，
八核调用已有汇编 MMU probe（独立栈/寄存器），检查 DDR PAR Normal NC 0x44、
UART 翻译、未映射地址故障、各核 scratch 与 SCTLR 恢复。页表在试验期间只读，
各核仅访问自己的 scratch/栈，DCache 始终关闭；USB/eMMC 不参与试验。
该阶段为后续共享 Normal memory 原子操作做准备，不执行原子操作或验证 Cache 一致性。
新增代码尚未编译及实机验证。

实机 `24d6a12`：八核 scoped EL3 MMU 8/8 PASS，DDR PAR=0x4400000007004900，
ESR=0，SCTLR 恢复，独立 scratch 验证通过。新增 `smp atomic`：在独立 scratch
页偏移 512 的共享 64 位计数器上，各核临时 M=1/C=0，Normal NC，执行
256 次 LDAXR/STLXR，公共 24MHz timer 起跑，记录重试数及 ESR，最终 2048。
NC 独占监视器支持依赖 SoC，试验限制失败重试和时间、复用同步异常恢复；
失败后不再分发任务，物理复位。未启用 DCache、未验证锁或完整一致性。
新增代码尚未编译及实机验证。

实机 `f88cffd`：NC 原子试验八核均同步异常，A55 ESR=0x96000035（不支持
独占/原子访问），A76 ESR=0x96000410（同步外部 abort），PAR 属性 0x44，
重试 0，done=0xff/pass=0。改用既有专用 cache block 0x07200000 的 WBWA
Inner Shareable 映射，C 临时启用；其他内存仍 NC。八核各自 invalidate
后用 NC flags rendezvous，再执行 256 次独占加法；第二次 rendezvous 后
各核清理 counter line，恢复 SCTLR；CPU0 只在全部完成后读最终值。
异常/超时停止试验，维护异常 fail-stop 需物理复位。未改 DMA 属性和时钟。
新增尚未编译或实机验证。

实机 `ef4d9f4`：WBWA 原子加法 2048/2048 PASS，PAR=0xff00000007200980，
八核 ESR=0，独占重试 24/36/43/52/272/301/271/248，299961 tick。
新增 `smp lock`：复用专用 WBWA cache line 和双 rendezvous；8 核各
256 次 LDAXR/STXR 获取锁、STLR 释放，锁内普通读写 count、owner、
complement，校验互斥与数据关系，最终 lock=owner=0、count=2048、
complement=~2048。限时/限重试，异常停止试验；不是通用内核锁，
不修改运行期队列、时钟或 DMA 属性。尚未编译及实机验证。

实机 `10b509c`：spinlock 2048/2048 PASS，lock=owner=0，complement=~2048，
ESR 全 0，620800 tick。新增 `smp pool`：专用 WBWA scratch 页中的 64 项
共享任务池，八核 C worker 使用自旋锁领取任务（每核先领一项，随后动态竞争），
锁外计算平方和，每项记录 owner/result/done，CPU0 在所有核完成且恢复后校验。
复用双 rendezvous，清理完整 4KiB scratch；C callback 使用独立 fail-stop
异常向量，超时返回失败。此试验是有限批次，不是持续运行的通用任务队列；
不修改正式 USB/eMMC、时钟、MMU 常驻策略。待编译及实机验证。

实机 `646befe`：共享 C 任务池 64/64 PASS，CPU0..7 完成 15/17/14/14/1/1/1/1，
147672 tick（6.153ms，含 5ms 起跑等待），ESR 全 0，MMU/DCache 恢复。
新增 `smp gic`：依据 Linux rk3588-base.dtsi 的 GICD/GICR 地址窗口，
读取 PIDR2/CTLR/TYPER 和各 redistributor affinity/WAKER/SGI-PPI 状态；
八核各自读取 PFR0、DAIF、SCR、VBAR、ICC_SRE_EL3，SRE 已开才读其他 ICC。
无 GIC 写入、不读 IAR、不启用 IRQ/FIQ、不发送 SGI；仅为 IPI 初始化准备。
新增尚未编译及实机验证，MMIO 可访问性尚待实机确认。
