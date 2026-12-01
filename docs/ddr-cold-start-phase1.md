# DDR v1.18 冷启动逆向：阶段 1

原厂固件二进制 SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。
调用图中所有地址均为文件偏移，而非运行地址。

## 已确定调用关系

- 0x9f8 BL 0x992c：DDR 初始化主路径。
- 0x9974 BL 0xcf38：填充四通道描述符，每通道 0x20 字节。
- 0x9a50 BL 0xced0：全局硬件握手，见下文。
- 0x9c18 BL 0x6dc4：配置生成；也在 0xa89c 调用。
- 0x8b5c 和 0x8e3c BL 0x6aac：通道 PHY 配置封装。
- 0x6ad8 BL 0x6180 和 0x6b20 BL 0x6214：独立封装分支。
- 0x75d8 频率切换路径在 0x78a4/0x78c0 调用 0x6180 和 0x6214。
- 0xb958 打印 "out"；0xb964 在返回前仍调用 0x10364。

0xcf38 构建描述符 {CTL, PHY, PHY_CRU, other}，每个指针 64 位：
CTL=F7000000+channel*01000000, PHY=FE0C0000+channel*10000,
PHY_CRU=FD800000+channel*4000, other=FE000000+channel*2000.
全局描述符 +0xb8 = FD8D0000（0xcfe8/0xcfec）。

## 全局握手（0xced0..0xcf34）

基址为 *(descriptor+0xb8) + 0x8000 = FD8D8000。
由指令推导的序列（寄存器块功能/名称仍未知）：
```c
write32(base + 0x110, 0xf000f000);
while (!(read32(base + 0x118) & 0xf0000000)) {}
while (!(read32(base + 0x120) & 0xf0000000)) {}
write32(base + 0x160, 0x00030003);
write32(base + 0x154, 0x00030003);
while (!(read32(base + 0x184) & 3)) {}
write32(base + 0x154, 0x00030000);
while (read32(base + 0x184) & 3) {}
write32(base + 0x160, 0x00030000);
write32(base + 0x110, 0xf0000000);
```
测试条件是任意一位，而非所有位。原厂循环无界。
不要在运行中的 DDR 系统执行该序列。后续实现需有界轮询、确认寄存器归属及冷启动环境。

## PHY B0/B8 写入来源

函数 0x6214 计算 x6 = descriptor + channel*0x20（0x6234/623c）。
0x6264 加载 x19 = [x6+8]，即 PHY 基址。0x6238 从 [x2+0x230] 加载 x20。
0x6598..0x65ac 和 0x65b4..0x65d4：
```c
v = read32(phy+0xb8);
write32(phy+0xb8, (v & 0xfffff000) | (read32(cfg+0) & 0xfff));
v = read32(phy+0xb0);
write32(phy+0xb0, (v & 0xfff800fe) | 0x0002ef00 | config_byte);
```
config_byte 来自 0x65cc 的 LDRB [x0]；确切来源/语义尚未解析。B8 低 12 位与观测频率匹配，B0 bit0 随低/高频改变。两者均不能确立如何启动训练。不要重放 B4 DLL 结果。当前证据不足以实现完整 CODE471。

## v0.9 诊断

ddrseq 只读上述轮询循环引用的三个状态地址。memtest 仅写加载镜像内私有 4096 字节 BSS 数组，使用全零、全一、交替位、地址模式、反地址模式及 walking-one 模式。不写任意 RAM 地址或存储。检查 MMU/D-cache 关闭，首次不匹配即停止。这是冒烟测试，不是全容量/保持/温度验证。两个命令均须显式执行。
构建：bash tools/build-ddr-test.sh freq-only v09。
提交时未验证目标板编译/运行。
