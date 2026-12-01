# RK3588 v1.18 LPDDR4X：电气配置与首次时钟切换

原厂二进制 SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。所有代码地址为文件偏移。未执行板卡操作。

## 1. 电气配置（32a0）

8c90 首次调用使用 H,ch,R,0,0,0。例程通过 2060 读取 image+11658 的 LPDDR4X 电气块，并通过 3228 读取 image+11725 的 528 MHz 频率行。125f0 的表指针为 ff012a08，对应 image+11a08。表为 64 个递增的无符号 16 位条目，166..699。32a0 将请求值限制在范围内，再选择首个 >= 请求值的表条目（354c 循环）。本输入请求 249（0xf9），索引 10。
34a0..34d8 从 240/divisor 计算整数驱动相关字段，而非训练后快照。选定 30,30,30,40 时，R[1c4,1c8,1cc,1d0]=7,7,7,6。R[2c8]=10（CH0）；R[2d8]=0。确切寄存器字段名仍为暂定。

3808/381c 的辅助函数 1f88 在 type-8 分支将两个原表值 500 转为 MR 字节 0x5c。先写 B+508、B+50c 低半字并提交，再调整 B+504,508,50c 高半字并再次提交。

## 2. 实际本地离线执行

扩展现有受限 LLVM 反汇编解释器，加入实际 32a0 指令、1f88、2730 及表字节。生成器 641 步、DDRCTL 497 步、电气 436 步、第二 PHY 封装 313 步：共 1887 步。1703 个不同指令字 FNV-1a32 4e98a04d，独立核对仓库字节一致。数据表 FNV 0aea8583（11a08..11a88），指针块 FNV 4eed1215（125f0..12600），均独立匹配。解释器使用部分代码/数据段，不是全系统模拟器。代码 3ba729e 扩展完整二进制封装，仍未集成测试。

电气轨迹：16 次写入 + 16 次读取：
```
R pc=03560 addr=fe0c03c8 value=00000000
W pc=03588 addr=fe0c03c8 value=f7000000
R pc=03594 addr=fe0c03d4 value=00000000
W pc=035c4 addr=fe0c03d4 value=003f3f3f
R pc=035cc addr=fe0c03dc value=00000000
W pc=035d4 addr=fe0c03dc value=073f0000
R pc=035dc addr=fe0c03e0 value=00000000
W pc=035f4 addr=fe0c03e0 value=00003030
R pc=035f8 addr=fe0c03e0 value=00003030
W pc=03608 addr=fe0c03e0 value=00003030
R pc=0360c addr=fe0c000c value=00000000
W pc=03614 addr=fe0c000c value=00000000
R pc=03620 addr=fe0c03ec value=00000000
W pc=03630 addr=fe0c03ec value=00000a0a
W pc=038ac addr=f7010c80 value=00000000
R pc=038bc addr=f7000508 value=00000000
W pc=038c8 addr=f7000508 value=0000005c
R pc=038d0 addr=f700050c value=00000000
W pc=038dc addr=f700050c value=0000005c
W pc=02738 addr=f7010c80 value=00000001
R pc=0273c addr=f7010c84 value=00000001
R pc=038f0 addr=f7000504 value=00300000
R pc=03a30 addr=f700050c value=0000005c
W pc=03a78 addr=f7010c80 value=00000000
R pc=03a7c addr=f7000504 value=00300000
W pc=03a88 addr=f7000504 value=00310000
R pc=03a8c addr=f7000508 value=0000005c
W pc=03a98 addr=f7000508 value=0000005c
R pc=03a9c addr=f700050c value=0000005c
W pc=03aa8 addr=f700050c value=0006005c
W pc=02738 addr=f7010c80 value=00000001
R pc=0273c addr=f7010c84 value=00000001
```

两次 c84 读取都是脚本化确认。六个 PHY 前缀寄存器以用户观测值为初始值，其余初始为零。未建模真实复位/地址映射和提交副作用。不要作为实机写入重放。

所得 INITMR2=0000005c、INITMR3=0006005c 与原厂初始化后 528 MHz 观测一致，解释之前五处差异中的两处。21 个频率相关基线字中已有 18 个匹配；DRAMSET1TMG14、RFSHSET1TMG1、DFITMG0 仍不同。第二次 PHY 调用读取更新后的 MR 字，产生 PHY+a80=5c000914 而非 00000914；其余 6214 轨迹不变。此结果取代独立无 32a0 的比较，不取代实际硬件基线。未模拟训练或实机 DDR 状态。

## 3. 频率切换（2944 -> 17bc）

90f0 首次调用参数为通道、bank=0、请求 PLL 速率=1056。105f0 返回 24000000；17e8 除以 1000000 -> 24。
1858..18b8 搜索 S=0..6，使 VCO 在 3300..6600。1056 时 S=2，VCO=4224。首个 P=1；M 从 floor(6600/48)=137 降至 88，使 VCO=48*88/1。
因此预测 CON0=58（M）、CON1=81（P=1,S=2），与移除旁路后的原厂 528 MHz 基线一致。PLL 请求 1056，DDR 速率参数 528；无直接硬件频率测量。

原始 header 选定块 +c=0d680000 的 bits [8:1]=0，故 18f8 跳至 1ac0，再至 1a90 的 Bank A 整数路径。18ec 保存 CRU+594，18f0 临时写 00c00040；1a90..1a5c 设置 PLL 旁路，配置 M/P/S，等待锁定后清除旁路，再由 1a60..1a70 恢复掩码路由位。原厂即使 1000 次锁定轮询超时仍继续；本代码有意超时返回而不移除 PLL 旁路。

解码的 CH0 2944 顺序：
- C+c80=0，C+510 清 bit0、置 bit5、提交，等待 DFISTAT.bit0=0。
- GRF+130=00080000，延时 1us，GRF+130=00030000。
- 跳过 LPDDR5 专属 PHY 复位写入。
- 上述 17bc 整数 PLL。
- PHY_CRU+300=00010000，PHY_CRU+a00=00020000。
- GRF+130=00080008。
- C+c80=0，C+510 清 bit5、提交，等待 DFISTAT.bit0=1。
- C+c80=0，C+510 置 bit0、提交。
其他通道使用相同描述符步长与 GRF 选择（ch0/1 fd59c000，ch2/3 fd59d000；偏移 130+4*(ch&1)）。

## 4. 主机测试的 C 片段

boot/ddr_cold/freq528.c 通过注入 IO 实现固定冷启动 type-8、Bank A、528 路径，并非完整初始化。无实机后端。
模拟测试构建：
    cc -std=c11 -Wall -Wextra -Werror -O2 boot/ddr_cold/freq528.c \
       boot/ddr_cold/test_freq528.c -o /tmp/test-freq528
    /tmp/test-freq528
实际本地输出：
    528 MHz frequency switch: 4 channel address tests + 6 timeout tests PASS
成功时 24 次写入；测试覆盖三次提交超时、两次 DFISTAT 等待、PLL 锁定等待及无效通道。PLL 超时时恢复临时 CRU 路由而不移除 PLL 旁路。部分硬件状态仍需冷重启。此前 DFI/MRW/MRR/PHY 模拟测试也重新运行通过。
未修改 Monitor 或实际 DDR 写入。下一步：41b8 第一轮训练路径及完整 89dc 顺序；宣称 DRAM 可用前必须在板卡验证真实状态/几何反馈。
