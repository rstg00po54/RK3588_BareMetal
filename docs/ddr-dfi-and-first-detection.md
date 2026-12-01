# RK3588 DDR v1.18：首次 DDRCTL 配置之后的流程

来源：reference/rkbin 中未修改的 DDR v1.18 二进制，SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。指令偏移相对于文件。使用 LLVM objdump 重新解码实际指令字。本次未执行目标板代码或硬件写入。

## 1. 89dc 中 5e38 返回后的第一轮循环

B=DDRCTL descriptor[0], C=B+10000, A=B+30000, PHY=descriptor[8]。
DDR GRF 区域为 H[c8]（通道 0/1）或 H[d0]（2/3）。
G=R+channel*6c。原始初始几何 Rank 字段=2，G[18]=G[1c]=17。正常首个 LPDDR4X 候选 type=8，mode=0。

- 8c08: B+d0c = (old & ff00ffe0) | ((H[e8]&ff)<<16) | (H[ec]&1f)。采用原始 H 标志时将 13 插入低五位。
- 8c14: C+280 |= 80000000。
- 8c20: (B+20000)+4 |= 10000。跳过 LPDDR5 专属分支。
- 8c7c: C+8 &= fffffffc。
- 8c90：调用 32a0(H,ch,R,0,0,0)。大型 PHY/电气配置例程，仍需重建完整分支和输出。
- 8cd8 -> 91c8：非 type9 地址映射行 = 4*(!asymmetric_or_single)。初始行数相等且 G[0]=2 时，row=4。8d20 将表字写入 A+4；8d24 将行索引存入 G+38。11530 处第 4 行，40 字节：
  073f3f3f070707003f3f00000000001f000000000808081f08080808080808080808080808080000
  首个小端字 = 3f3f3f07。8d44 通过 1150 将剩余 36 字节复制至 A+c。这是初始映射，不是最终几何。
- 8d88 -> 91d4：由于行字段=17，将 1f OR 至 A+1c/20 所选 5 位字段，循环直至行阈值。9204 对非单 Rank 调用 c6e8；在此精确二进制中 c6e8 为 RET。
- 8ddc 调用 175c(H[88],ch,0)，释放控制器复位。
- 8de8: C+b84 |= 2。
- 8df4: (B+20000)+90 &= ~1。
- 8df8: C+c80=0；8e04: C+510 &= ~1。
- 8e0c：调用 2730(B)，见下文。
- 8e24: (B+20000)+90 |= 1；8e34: C+b84 &= ~2。
- 8e3c：调用 6aac(H,ch,R,0,0)，因此走 6214 而非初次 mode-1 的 6180。6214 完整电气配置仍未验证。6214 返回后 6b24..6b2c 清除 PHY+a1c bit18。
- 8e58..8e64 遍历所有活动通道，条目 0xf 表示不存在。

## 2. DFI 初始化的独立全通道循环

这是关键顺序约束：其他活动通道尚未配置时，不要在单次调用中完成每个通道的开始与结束。

第一轮（8e80 -> 9218..9254）：
    PHY+b0 &= ~0x20
    C+c80 = 0
    C+510 (DFIMISC) |= 0x20
    2730(B)
    wait (C+514 (DFISTAT) & 1) == 1
    advance to next channel

所有第一轮确认完成后的第二轮（8e9c..8edc）：
    C+c80 = 0
    C+510 &= ~0x20
    C+510 |= 1
    2730(B)

2730..2744 为配置提交：
    C+c80=1; wait (C+c84 & 1)==1.
原厂无限轮询。C 片段加入有限轮询次数及读取未成功时的 1 us 延时。这些限制无法恢复总线事务本身的挂起。

## 3. MR 操作与初始正常状态检查

89dc 第三轮 8f00：
- 8fb4 轮询 C+14 STAT[2:0] == 1。
- 类型 7/8 且 H[100]==0 时发出模式寄存器命令：
  8ff8：MR11，Rank 掩码按 w1 传入（STAT 掩码为 1），数据为 B+508 高半字，经 2290 截断至字节。
  9010：MR11，Rank 掩码 2，数据为同值 & ~0x70。
  9024：MR12，Rank 掩码 3，数据为 B+508 低半字。
  9048：仅 mode !=0 时 MR14（首次冷调用不是）。
  9060：MR22，Rank 掩码 3，数据为 B+50c 高半字。
  此阶段必须从已配置时序 Bank 读取这些数据，而非仅依据此前零初始化的合成轨迹。
- 906c 设置 C+280 bit31；9074 调用 169c(B)，9080 清除 bit31。169c 等待 C+b90 bit16 清零，设置 C+b8c bit16，再等待清零。

2290 MR 写入：
    wait MRSTAT(C+90).bit0 == 0
    C+80=rank_mask<<4
    C+84=(mr<<8)|(data&ff)
    C+80 |= 80000000
    wait C+80.bit31 == 0
    wait MRSTAT.bit0 == 0

2dd8 MR 读取：
    C+80=01000030
    wait MRSTAT.bit0 == 0
    C+80=(rank_mask<<4)|1
    C+84=mr<<8
    C+80 |= 80000000
    wait C+80.bit31 == 0
    wait MRSTAT.bit16 == 1
    return C+94 & ff
注意原厂 2de4 前导写入在等待忙状态前执行。

## 4. PHY 握手与时钟切换

9084..90d8（每通道）：
    PHY+3d0=(old & ffff0000)|7
    PHY+3c8=(old & fffbfff3)|00040004
    PHY+3c8 |= 2
    wait PHY+3cc.bit0 == 1
    PHY+3c8 &= fffbfffd
90f0 调用 2944(H,ch,&R[1b4],H[fc],2*R[1b0])。首个 LPDDR4X 528 候选请求值为 1056，这是 PLL 例程参数，不是新的实测 DDR 总线频率。2944 先设置 DFIMISC bit5 并清除 bit0，提交并等待 DFISTAT.bit0 == 0；更改 DDR GRF 路由并调用 17bc。2a2c 写 PHY_CRU+300；随后清除 DFIMISC.bit5，提交并等待 DFISTAT.bit0 == 1，设置 bit0 后尾调用 2730。精确 PLL 参数选择仍需验证。
9100..9118 通过 bad8(H,R,0) 恢复临时全局时钟。
911c..91a4 每通道使用表 byte1 更新 PHY+b0，置 bit6，等待 PHY+b4 bit18 置位，再写 GRF+130（CH0）为 100000 和 200000。89dc 仅在此循环后返回 0。

## 5. 89dc 返回后的首次检测

主流程 9e24 调用 89dc(H,R,0)；非零则走 a850 失败路径。
LPDDR4X 在 9e9c 第一次调用 41b8 时 w6=16（9f10 分支），w2=w4=w5=0，w7=1，栈参数=255。41b8 是较大的训练/探测例程，各模式精确训练含义尚未确定。解码函数体前不要将其命名为具体 JEDEC 训练操作。
9f9c 执行 Rank 选择器 1 的 MR14 MRR。重新解码 9fa4/9fb0 的 CCMP NE：type7 接受 4d，type8 接受 5d；所选类型不匹配进入 9fb8 失败分支（w26=-1）。匹配则执行 9f28 MR14 写入及 9f6c 另一次 41b8 调用（w6=8）。错误处理取决于通道和结果。
a06c 调用 Rank1 MR8 的 MRR。type7/8 分支 a080..a0f0 更新几何：
    G+8=3, G+4=10, G+10=1
    G+18=14+((((MR8>>2)&15)+1)>>1)
    if (((MR8>>6)&3)==1) { G+10=0; G+18++; }
    additional bit2 branch controls G+14.
这些是从指令推导的临时几何字段公式，并非实际观测 MR8 数据。追踪 a6f8 及后续代码以完成几何解码和地址映射。

## 6. 已实现并测试的主机片段

boot/ddr_cold/dfi_fragments.c 和 test_dfi_fragments.c 实现五个独立原语（DFI 开始、完成、MRW、MRR、PHY 确认）。
本地构建：
    cc -std=c11 -Wall -Wextra -Werror -O2 \
      boot/ddr_cold/dfi_fragments.c boot/ddr_cold/test_dfi_fragments.c \
      -o /tmp/test-dfi
    /tmp/test-dfi
实际结果：DFI/MRW/MRR/PHY fragments: mock success, timeout and argument tests PASS
MRR 测试最初失败，因为模拟在触发前继承了 MRW 的读取值；修正模拟后保留 MRR 选择器。
这些仅为注入寄存器回调的主机测试，无固件集成，不宣称 DDR/DFI/训练实机成功。
下一步：重建 32a0 和 6214 实际冷启动路径；解码 41b8 及剩余几何/第二轮初始化。板卡保持当前部分前缀状态，不要求新操作。

第二轮训练与 MR8 几何跟进：[ddr-training-41b8-mode8-geometry.md](ddr-training-41b8-mode8-geometry.md)。
