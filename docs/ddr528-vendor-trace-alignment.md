# 固定 528 MHz 原厂轨迹对齐（仅离线）

此前规范化比较排除了 52 次独立 C 实现的写入：
- 4 个通道 * 首次 CA 选择后的 4 次 MR12 命令写入；
- 4 个通道 * 首次 MODE8 后的 5 次无条件 PHY latch 写入；
- 4 个通道 * 第二次 CA 选择后的 4 次 MR12 命令写入。

原厂在 0x9fe4..0x9fec 和 0xaa08..0xaa10 的保护条件使用
无符号 (freq-533)<=532；固定 528 MHz 得到 0xfffffffb。
因此不会选择可选脉冲。
此前 MODE8 实际输入审核执行的是原始指令，而非物理 PHY 模型。

DDR528_VENDOR_TRACE 仅省略这些有意增加的操作。
保留 CA 已知失败间隙拒绝、有界轮询及其他安全检查。
预处理器保护禁止在裸机构建中使用该选项。
现有物理候选镜像和基线测试保持原有行为。
这还不是实机修复。

原生 GCC 限定范围测试使用实际 probe528、train528、
train528_mode8 和 ca_scan 源码，并使用桩化首次初始化、
几何结构及 MR 命令事务执行两种配置。结果：
- probe：1104 -> 1068 次写入；53 -> 49 次 MRR；20 -> 16 次脉冲
- 第二次 CA/MODE8：968 -> 952 次写入；40 -> 36 次 MRR
- 完整限定范围写入流：2072 -> 2020，恰好删除 52 次，
  没有其他地址/值差异，已在本地验证。
- 两个修改模块均以默认行为通过 Clang AArch64 裸机编译；
  裸机构建正确拒绝仅主机使用的标志。
原生限定范围测试数据不证明完整原厂等价性。

复现限定范围的计数测试：
```sh
cd boot/ddr_cold
for flag in '' '-DDDR528_VENDOR_TRACE'; do
  cc -std=c11 -O2 -Wall -Wextra -Werror $flag \
    test_vendor_trace_alignment.c probe528.c train528.c train528_mode8.c ca_scan.c \
    -o /tmp/ddr528-align-test
  /tmp/ddr528-align-test
done
```

现有完整原始字模拟比较新增选项：
```sh
node tools/ddr-v118-main528-compare.js --vendor-trace
```
它不调用 normalize()，直接比较原始地址/值对，
并要求每种合成评分模型均为原始的 7640 次写入。
本轮未执行完整比较：本地容器无法获取完整检出（GitHub DNS 受阻）；
通过连接器修改的内容已与原生测试过的 blob 核对。
运行之前不得报告该比较通过。本次不要求额外板卡测试。
