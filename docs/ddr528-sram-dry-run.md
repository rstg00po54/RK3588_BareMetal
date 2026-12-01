# 仅在 SRAM 内执行的 DDR528 空跑测试

本应用是向目标平台集成迈进的一步，不是会写入硬件的 DDR 驱动。
现有稳定的 SRAM Monitor ABI1 保持不变。
所有地址都是模拟数组中的键；没有物理 MMIO 回调、DRAM 读写、
训练或真实时钟改变。

## 构建

    make -f boot/ddr-cold-sram.mk
    # out/sram-ddr-dry/ddr528-dry.bin

默认使用 clang --target=aarch64-none-elf、ld.lld、llvm-objcopy。
可通过 AARCH64_CC、AARCH64_LD、AARCH64_OBJCOPY 选择 GNU 交叉工具链；
本轮未测试该工具链。
应用使用现有 ABI1 entry.S、link.ld 和 app_abi.h。
原生 test_probe528.c 现在也通过 PROBE528_EMBEDDED 暴露 app_main。
两种模式共用相同的模拟回调。
16456 字节的模拟数组与 956 字节的结果显式放入已加载的 .data，
而不是栈/BSS。模拟断言失败时锁存错误，并对数组溢出进行保护。
链接了一个小型裸机 memset/memcpy 实现。

## 实际构建结果

本地重建的 /tmp/rk-regression 源码树，clang AArch64：
首次链接失败，因为缺少 probe528.o，且编译器将断言锁存变量放入 BSS。
两个问题均已修复。
最终二进制 35060 字节；ELF AArch64 入口 0；ABI 头部字为
31504153,1,10,0（十六进制）；无 ELF 重定位项或未定义符号，无 BSS；
.data 为 17416 字节。报告的最大单个静态栈帧为 304 字节；
编译器报告的各函数静态栈用量之和为 1920 字节，
不是实测栈峰值，也不包括 Monitor 回调。
槽位上限 61440 字节，预留 4096 字节栈。
PC 相对寻址代码使用页对齐的槽位。
板卡上的实际 AArch64 执行尚未测试。

二进制 SHA256（本地 Clang 构建）：
4fa9d9cf6debd40a1a4a0bba7a75a744db2a4caec2350b161caef2a3d042597d

原生 app_main 测试框架运行两次，每次执行三个脚本化四通道场景，
两次调用均返回 528d0000。空 API 被正确拒绝。
修改后全部 11 个原生回归可执行文件及保存的轨迹测试数据再次通过。
修改后的 test_probe528.c 仓库 blob 与本地已测试源码一致：
b5e9817d1ca03b0fa13534c94a520ce4066e724b。
其他源码的本地副本来自此前轮次，不是全新克隆。

## 可选目标平台测试（现有 Monitor）

    sudo sram-usb exec out/sram-ddr-dry/ddr528-dry.bin

预期串口输出：
    [DDR528 DRY] SRAM-only mock; NO MMIO
    [DDR528 DRY] four-channel scenario PASS
    [DDR528 DRY] four-channel scenario PASS
    [DDR528 DRY] four-channel scenario PASS
    [DDR528 DRY] PASS; real DDR unchanged

预期应用返回 528d0000，主机输出 APP RETURN PASS。
本测试可在当前只完成部分初始化前缀的板卡上执行，因为它不访问物理 DDR 寄存器；
仅针对这项空跑测试，不需要进入 MaskROM 或重新上电。
它不能证明 DDR 初始化可用。
如果 Monitor 挂起，应停止并采集串口输出，而不是反复重试。

首次物理 DDR 探测前的剩余工作：冷启动入口验证、
USB/时钟归属、有界且带日志的物理 MMIO 后端，
对照原始反汇编审核完整 89dc 顺序。
真实的几何结构相关第二阶段和最终地址映射、最终训练及 DRAM 完整性，
仍是相互独立的里程碑。
