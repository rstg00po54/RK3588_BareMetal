# 首次固定 528 MHz 四通道 89dc 集成

boot/ddr_cold/first528.c 新增仅主机入口 cold_first528()。固定 LPDDR4X type8、首轮探测几何（候选 Rank 2，相等行数 17）、Bank A、FSP0、四个活动通道。无实机 MMIO 后端，不修改 Monitor。尚不调用主流程后续训练函数或执行实际 DRAM 访问。

## 重新核对源细节

使用 clang/llvm-objdump 从实际仓库二进制字解码原厂 175c、bad8、17bc 的 24 MHz 路径、11530 的 row4 映射。复用 currentddr.o、next.o、postctl.o、dfi.o 中 89dc 的本地反汇编及 pllnext.o 的频率切换。

175c 复位寄存器地址：
    FD7C0000 + 4*(0x294 + ch + floor(ch/2))
mask = 0x1180 >> (4*(ch&1))。
得到 A50/A54/A5C/A60，掩码 1180/118/1180/118。
8a84..8ac8 使用 bit 40 或 4，8b60..8bc4 使用 bit 8 或 1。
17bc 请求 24 MHz 时通过 PHY_CRU+0=80008000 选择 A 旁路。
bad8 保存 CRU+280/+304，以 03000000/0fc009c0 选择临时时钟。9118 将两个保存字 OR ffff0000 恢复。这有意匹配原厂，不像 stage1 那样每通道后恢复。
11530 初始地址映射 row4 由十个字组成，第一个写 B+30004，其余写 B+3000c..3002c。91d4 加入 row18 禁用字段。这仅为初始双 Rank 探测映射。

新序列包括初始 PHY+bf4=9 / PHY+000 RMW、5e38 后 D0C、ZQCTL 和 FSP 选择、32a0、初始映射、控制器释放复位、配置提交及 6214。所有 DFI 开始均在任何 DFI 完成操作前结束。随后逐通道正常状态等待、MR11/12/22、ZQ 和 PHY 请求、528 MHz 切换。仅全部四次切换后恢复全局时钟，再等待全部四通道 PHY+b4 bit18。

## 实际主机回归

在 /tmp/rk-regression 编译并运行：
make -f boot/ddr-cold-host.mk clean test
十个原生可执行文件及此前轨迹夹具全部通过。新增集成结果：
    first528: 4-channel ordered mock success, 760 writes, 462 reads
    first528: 40 injected stage/channel failures + invalid argument PASS

该测试链接实际原生控制器、电气/时序、DFI/MRW/PHY 确认及频率切换片段。脚本化 DFI/PLL/MR/ZQ 响应，无实机硬件状态机。断言检查全通道顺序、初始映射、时钟恢复写入、所选 MR 字、PHY 前缀和最终 PHY 频率字段、复位寄存器地址。故障注入覆盖每通道十阶段（含 PLL 锁定超时）。失败后不继续，不回滚部分状态。状态报告精确阶段/通道/返回码。重复失败需要冷重启。MMIO 事务挂起仍超出有限轮询范围。

集成序列由反汇编推导且具有模拟顺序测试，并非完整 89dc 原厂指令差分轨迹。此前单项配置保留既有差分覆盖。寄存器复位值、确认行为及时钟域可访问性仍未实机验证。

本地已测源码 SHA256：
first528.h e2451763947b318b7c6e2654321aaf42c3a296581c2e9f58b6493e9a1f495ded
first528.c e611b0a7b04d4ef9425a4b6e4537321afa9f917d568ffbfa2f30167cfefb271a
test_first528.c 9ef5c044353c538513a0f4900d14de066e54befb2c521145fec415fb7dac8518

## 后续条件

主流程 9e48..a218 必须集成现有第一和第二原生训练函数、仅 CH0 的 MR14 拒绝检查、MR14 配置、9ff0 的 PHY 脉冲和几何探测。不要将 F528_DONE 理解为内存已训练。状态机不包括 PMU 冷启动检查、目标 MMIO 后端、第二轮几何相关时序、最终映射或内存测试。不要在当前部分前缀板卡运行。本次不要求用户操作板卡。
