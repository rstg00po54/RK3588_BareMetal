# DDR528 实测几何与第二轮方案

用户提供成功实机探测日志（2026-11-30, 013122）：
first stage=17, probe stage=12, rc=0, candidate mask=15。
四通道均报告 MR8=0x12、一个 Rank、g[6]=16、g[7]=0、g[10]=16、CA passing=0x55500、selected=10、DFI=17。Mode8 周期为 513,510,508,504。串口采集包含重复/错位文本；后续结果摘要确认这些值。这不证明 DRAM 可寻址。之前原厂 Loader 报告 4 GiB。

## 精确限定映射推导

原厂 v1.18 在 8cb4..8cd8 的指令字：
29430002 b8636a81 6b00005f b941b682 1a9f07e0 7100043f
1a9f17e1 7100245f 2a010000 54002781.
LLVM 反汇编确认不对称行或单 Rank。非 type9 分支 91c8 将该位与 1 异或再左移 2，故索引 0。表 11490 为 10 字。8d7c 从 18 而非 17 开始行禁用循环；row0=16 时 91d4..9200 对 A+1c 应用移位 24 与 16。Rank 数为 1 时 8d90..8da4 将 0x3f OR 至 A+4。

候选控制器值 A+4=3f3f3f3f、A+1c=1f1f0707，以及 second528_plan.c 其余字。四等通道且映射索引 0 时 bb34..bd84 得八个系统映射字 2021,a00,1400,2800,0,20,40,0 及镜像。这是原厂指令路径预测，并非实机回读。

## 测试与状态

本地原生 C 编译 -std=c11 -O2 -Wall -Wextra -Werror：
second528 plan: observed four-channel geometry PASS
second528 plan: 1159 rejected inputs PASS; NO MMIO
规划器 AArch64 裸机 clang 目标文件编译也通过；尚未链接/集成（目标文件调用 memcpy/memset）。
在仓库根目录运行原生测试：
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/second528_plan.c boot/ddr_cold/test_second528_plan.c -o /tmp/second528-plan-test
    /tmp/second528-plan-test

## 仍然锁定

规划器不写硬件。MSTR 01080002 为现有 mode1 控制器候选；MR14=5c 来自首轮时序 Bank，尚未验证第二轮时序生成。验证 6dc4/5e38 mode1、32a0/6214 模式相关参数、MR 命令顺序、最终训练、通道映射调用顺序与地址空间路由前，不可在芯片重放方案。源码记录仍有未解决刷新时序及训练后保存状态指针角色。尚无 DRAM 测试。本次离线修改不要求目标板操作。
