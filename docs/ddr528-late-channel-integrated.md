# 固定 528 MHz 后期通道集成差分

原厂 v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365。离线参考，无目标 I/O。范围：固定 LPDDR4X type8、FSP0、单 Rank、1GiB/通道、四通道。

原厂 b6d8 的 mask18/w7=0 分支跳过 CA，进入 MODE8。其 161 次写入在模拟前状态下匹配现有 cold_train528_mode8：PHY+4=20,+8=800000,+10=0,+14=2f,
+50=0,+b0=2ef61,+b8=210,+a24=2，粗延时寄存器为零；周期 511，前九个原始字 e000d8，末字零。不需要新 MODE8 算法。原厂 b154 的 3af4 在该固定 528 路径不写入即返回。

post528_late_channel 组合暂停（4 次写）、第一次扫描（292）、中间外壳（14）、第二次扫描（498）、MODE8（161）、恢复（5），共每通道 974 次写入。失败后不恢复，需要冷复位。封装无实机后端，未链接入实机镜像。现有 post528_late.c（CE24）及 test_post528_late.c 不变；新源码名以 _channel.c 结束，避免冲突。

实际原厂连续轨迹分别对零样本与候选相关脚本样本执行。经可逆通道地址规范化，四通道流确认完全相等。原生 GCC -O2 -Wall -Wextra -Werror 测试 8 个用例；各返回 stage7、974 次写、960 次评分读取、period511。导出的原厂 170 个边界/MODE8 对与此前精确验证的 804 个扫描对，在本地 Python 对全部 8 条原生流以相同规范化逐条比较：7792/7792 匹配。
FNV1a32（实际物理寄存器地址/值对）各通道：
zero 94b5c23a a2575f1b a4a69108 ec612251
vary d6281ca2 ba775d63 433f2c40 fe37d799.
MODE8 超时也停在 stage5，不恢复 C+180。AArch64 裸机封装编译，目标文件 1648 字节，自身栈帧 80 字节（不是完整调用链）。
上传 Git Blob 与本地已测文件核对一致：
post528_late.h 83470cebbe96c32bcc2e663718950f519bd03118
post528_late_channel.c dcdf5826b914d04cbfd7b5a5a1c9fa4b69834390
test_post528_late_channel.c b7e28ffbdc1f896c3b5377dabdfd984f5dad3de4

    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_late_channel.c boot/ddr_cold/post528_scan_sweep.c boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/post528_scan_score.c boot/ddr_cold/posttrain.c boot/ddr_cold/train528_mode8.c boot/ddr_cold/test_post528_late_channel.c -o /tmp/test-late-channel
    /tmp/test-late-channel
    node tools/ddr-v118-late-channel-compare.js

新 Node 运行器尚未在单个检出中端到端执行；上述精确比较由独立实际原厂和原生运行完成。非实机或时序验证。

原厂路径最后 40 次 MMIO 写入：
[7600,7618) bb34 映射发布（现有 map528_publish）
[7618,7622) b904/b90c/b914/b91c：四个通道描述符 pointer+24，在 fd800024, fd804024, fd808024, fd80c024 写 20002000。
b924 调用 20cc，反汇编构建 ATAG 风格记录（Magic 54410050 和 54410052），该模型无 MMIO 写入。
[7622,7640) CE24（现有 post528_late）。
b94c 以 x0=104000、x1 指向描述符 SRAM、w2=130 调用 160c；后续交接数据写入需分析。不可假定 MMIO 比较成功涵盖 DDR 或 SRAM 交接数据。
最终集成差分和精确临时内存测试顺序仍待完成，连续写入前原生比较、完整固件链接与硬件验证亦然。不要求新板卡测试。
