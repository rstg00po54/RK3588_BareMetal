# 固定 528 MHz 最终 MMIO 与交接序列化检查点

仅离线；无板卡、实机 MMIO 或存储写入。
原厂 v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365。

原厂完整运行最终映射后的内存审计：
- b924 调用 20cc；ATAG 链位于 001fe000。
- b92c 调用 ce24，发生在最终 40 次 MMIO 写入中的第 22 次之后。
- b94c 调用 160c(x0=104000,x1=ff0125d0,w2=130,w3=8)。实际指令 1624 将 w2,w3 成对存栈，162c 复制 16 字节，1630..163c 将 304 字节表复制到目标+16。160c 未显式初始化 Header 的 8..15 字节。模型参考中的零不是已确定格式要求。
- b964 调用调试辅助函数；110000 处以 DBGC 开头，观测 80 字节。调试序列化未恢复。

观测模型中的 ATAG 链：
 偏移 / 字数 / Magic / 校验和（如有）
 0   5  54410001  none
 20 12  54410050  f968b524
 68 48  54410052  ded32643
 260 36 54410059  8944060d
 404 16 54410058  4d707aa4
 468 76 5441005a  0cc2025a
 772 零终止项（8 字节）
总计 780 字节。原厂 a98..ae4 校验：初始 47c6a7e6，每字节 h ^= (h<<5)+(h>>2)+byte，32 位无符号回绕。哈希覆盖 header 与载荷，不含最后哈希字。原厂 b8c 添加头、校验、终止项并处理已有 tag 链；新代码仅序列化观测的固定空起始链，不是任意 tag 编辑器。载荷大小 36,180,132,52,292。不解释未记录字段。源字节从实际原厂完整运行解释器的理想稀疏 DDR 导出。

post528_handoff.c 原生 GCC -O2 -Wall -Wextra -Werror 测试：320 字节参数记录及 780 字节 ATAG 链与原厂逐字节一致。修改后重算校验，其他记录不变；容量不足/空载荷在写入前拒绝。AArch64 Clang -Os 裸机编译通过，目标文件 1944 字节。载荷生成（含原厂 bf80 几何相关记录）及调试记录仍待恢复。序列化器接收显式保留字节，不暗自编造原厂栈内容。

post528_finalize.c 封装现有 map528_publish 与 post528_late：
18 次映射写入 -> 4 次描述符写入，共 22 次 -> ATAG 回调 -> 18 次 CE24 写入 -> 参数回调。原文将中间步骤记为“4 descriptor+24 writes”，但同文实际验证的总数和回调位置为 40、22、40；保留原始记录可查。仅调用者提供缓冲区与回调，无实机后端，不意味着允许写 DDR。调试记录生成与原厂详细内存写入粒度未表示。原生测试使用实际现有 map528.c（Blob 44f52f349960737c0a98f1c1fa3dc1df8acb886d）、map528.h（55a2143d669b96515435ac01993782e99d253852）及 post528_late.c（6e05e1659d38746d4dca9dfb43a2365a9cf02897）。
模拟显式建模高字写掩码以检查 CE24 回读。40 个有序地址/值写入均与原厂 [7600,7640) 匹配；检查回调位置 22、40；任一失败即停，拒绝不完整后期掩码。回调测试使用独立于序列化测试的虚拟缓冲区。AArch64 Clang 目标文件构建 PASS。不宣称完整原厂寄存器状态相等或 DDR I/O。六个新增源码/测试/头文件 Git Blob 哈希均与本地编译版本核对。

复现：
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_handoff.c boot/ddr_cold/test_post528_handoff.c -o /tmp/test-handoff
    /tmp/test-handoff
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_finalize.c boot/ddr_cold/map528.c boot/ddr_cold/second528_plan.c boot/ddr_cold/post528_late.c boot/ddr_cold/test_post528_finalize.c -o /tmp/test-finalize
    /tmp/test-finalize
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete --handoff

原厂导出标志已测试：返回 0，7640 次 MMIO 写入，320/780/80 字节，五个校验值独立重算。下一步：连续原生写入前编排（含原厂几何与低频 PHY 后处理）、临时窗口内存测试、实际交接载荷生成、完整固件构建以及 SRAM 大小/栈/回读保护。尚无新目标板测试。
