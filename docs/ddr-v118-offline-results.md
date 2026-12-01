# v1.18 LPDDR4X 冷启动生成器及 DDRCTL 离线轨迹

## 范围及验证

输入：原厂 75320 字节 DDR v1.18 二进制，SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。本次使用本地受限 LLVM 反汇编解释器（非 Unicorn）。a0c 的 memset 例程使用字节填充捷径，其他执行指令均解释执行。无硬件访问。按地址排序的 1072 个不同执行指令字 FNV-1a32 b26c2d45，独立根据仓库二进制重算一致。数据块 115d0..11828 FNV-1a32 a1b636de 亦匹配。
生成器 6dc4 在 641 个解释步骤后返回 0（含 memset 捷径）。控制器 5e38 再经 497 步返回，53 次合成写入、15 次读取。控制器初始 MMIO 值为零，不是实际冷启动复位值；下方 RMW 写入不可盲目复制。未模拟训练、物理内存或实际控制器状态机。

## 静态分析修正

- 每通道初始几何字（十进制）：
  2,11,3,1,1,0,17,17,0,0,0,0,0,0,0。
  G+10 为 1，而非 0。清零的 0x6c 块其余为零。
- P+10 为 16（template+20 = 0x10，右移 4 再 8<<1），因此 T+1f4 为 10 而非 12。
- 5ef8..5f04 的 C+000 位宽表达式为 P[34]==16 ? 0x80000 : 0x40000，与较早文字相反。实际模拟 C+000=03080002。
- H.f0=1,H.f4=1,H.f8=0, H.e8=0,H.ec=13。R+1b0=528，R+1b4=8,R+1b8=4,R+228=P,R+230=T。
- 99e3b3d 修正参考几何断言。当前环境未安装 Unicorn，尚未运行。

## 生成的 P 与 T 块

下列值均为十六进制，未列出的字为零。P 148 字节；T 684 字节。这是固定 528 MHz 首次 LPDDR4X 候选参考数据，而非通用 DDR 时序生成器。T 含 6dc4 在 7140..717c 的后处理。

```
P
000:15 004:2 008:80000000 00c:80000000 010:10
028:8 02c:210 030:1 034:10 04c:28 088:1

T
000:210 004:19c80 008:6 00c:101d00
010:3 014:420 018:19c80 01c:101d00
020:80c 024:a 028:a 02c:c 030:a 038:8 03c:23
040:21 044:6 048:8 04c:8 054:486c 058:17 05c:16
060:c9 064:65 06c:2 070:cd 074:cd 078:7 084:6
09c:a 0a0:8 0a4:d 0c8:1 0d0:2 0d4:1 0d8:2
100:1b 104:28 108:b 10c:14 114:84 124:b 128:1
134:14 138:9 13c:30 16c:20 170:30 174:4 178:3
17c:8 180:3 184:1 188:7 18c:1 190:7 194:a
198:210 19c:10 1a0:3 1a4:84 1a8:35 1ac:6a
1b0:35 1b4:84 1b8:4 1bc:4 1c0:3 1c4:7
1e8:a 1ec:6 1f0:10 1f4:a
```

## 完整首次调用合成 DDRCTL 轨迹

以下为原厂指令偏移与地址。R=读，W=写。RMW 源读取除 F7010510 的重复操作外均为零。这些值不是实机脚本。前 29 次写入是 53e4 内时序设置。

```
W pc=05488 addr=f7000000 value=19161217
W pc=05498 addr=f7000018 value=00000009
W pc=054b8 addr=f7000600 value=82100101
W pc=054c4 addr=f7000604 value=000000c9
W pc=054d0 addr=f7000b80 value=00020000
W pc=054e4 addr=f7000588 value=00000204
R pc=054ec addr=f70005a4 value=00000000
W pc=054fc addr=f70005a4 value=00000801
W pc=0550c addr=f70005a8 value=00500003
W pc=05568 addr=f7000b04 value=0b180d07
W pc=0558c addr=f7000b08 value=00000025
W pc=055a4 addr=f7000b00 value=05417580
W pc=055c4 addr=f7000d04 value=00000808
W pc=0560c addr=f7000004 value=00070821
W pc=05678 addr=f7000008 value=060a1817
W pc=056ac addr=f7000d08 value=0000201f
W pc=0571c addr=f700000c value=000a1c21
W pc=0574c addr=f7000010 value=0a08060a
W pc=05784 addr=f7000014 value=08070806
W pc=057a0 addr=f7000030 value=00030000
W pc=057c0 addr=f7000034 value=00200004
W pc=057ec addr=f7000038 value=001600cd
W pc=0581c addr=f7000064 value=00041908
W pc=0582c addr=f7000608 value=00300000
W pc=05858 addr=f7000500 value=00140009
W pc=0586c addr=f7000504 value=00300000
W pc=05880 addr=f7000508 value=00000000
W pc=05894 addr=f700050c value=00000000
W pc=058b8 addr=f7000580 value=07190204
W pc=058c8 addr=f7000800 value=00100210
R pc=05ec4 addr=f7010280 value=00000000
W pc=05ecc addr=f7010280 value=20000000
W pc=05f34 addr=f7010000 value=03080002
W pc=05f54 addr=f7010200 value=00000136
W pc=05f5c addr=f7010288 value=00000001
W pc=05f64 addr=f7010508 value=80008000
W pc=05f88 addr=f7010c94 value=00000001
W pc=05fb8 addr=f7010d00 value=00020030
W pc=05fd4 addr=f7010d04 value=00060000
R pc=05fd8 addr=f7010380 value=00000000
W pc=05fe4 addr=f7010380 value=00000000
R pc=06034 addr=f7010394 value=00000000
W pc=06044 addr=f7010394 value=00000000
R pc=06048 addr=f7010c90 value=00000000
W pc=06054 addr=f7010c90 value=0000f000
R pc=06058 addr=f7010184 value=00000000
W pc=06060 addr=f7010184 value=00000001
R pc=06064 addr=f7010500 value=00000000
W pc=06078 addr=f7010500 value=00100011
W pc=0607c addr=f701018c value=00000000
R pc=06080 addr=f7010510 value=00000000
W pc=06088 addr=f7010510 value=00000004
W pc=06098 addr=f7010104 value=00000001
W pc=0609c addr=f7010108 value=00000001
R pc=060a0 addr=f7010118 value=00000000
W pc=060a8 addr=f7010118 value=00000000
R pc=060ac addr=f7010518 value=00000000
W pc=060b8 addr=f7010518 value=00000001
R pc=060bc addr=f7000804 value=00000000
W pc=060c8 addr=f7000804 value=000f0000
R pc=060cc addr=f7100804 value=00000000
W pc=060d8 addr=f7100804 value=000f0000
R pc=060e4 addr=f7200804 value=00000000
W pc=060f0 addr=f7200804 value=000f0000
R pc=060f4 addr=f7300804 value=00000000
W pc=06100 addr=f7300804 value=000f0000
R pc=06104 addr=f7010510 value=00000004
W pc=0610c addr=f7010510 value=00000004
```

## 与 528 MHz 原厂硬件基线比较

首次调用在检测前，docs/ddr528-baseline.md 为初始化后基线。DRAMSET1TMG0..6,12,13,25, INITMR0, DFITMG2, RFSHSET1TMG0/2, ZQSET1TMG0 和 RANKTMG1 与记录的 528 MHz 值匹配。差异是后续配置必要性的证据：
DRAMSET1TMG14=001600cd vs 00160098;
RFSHSET1TMG1=000000c9 vs 0000004a;
INITMR2=00000000 vs 0000005c;
INITMR3=00000000 vs 0006005c;
DFITMG0=07190204 vs 07110204。
不要将匹配理解为 DDR 就绪。下一步追踪 8bd8 之后的 89dc，再跟进 PHY 设置及 DFI/训练调用。目标板写入前仍需集成临时全局时钟状态。
