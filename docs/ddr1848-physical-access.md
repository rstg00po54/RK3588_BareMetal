# DDR1848 SRAM 实机结果与 MMIO 访问策略

用户提供的直接冷启动 SRAM 探测 UART 日志：从 FF006000 至 FF0193CC 的六个 SAVE、WRITE 地址全部通过，SRAM SPARSE PASS，探测程序验证恢复成功。该结果支持但不完全证明分离 SRAM 布局；这并非 DDR 测试。

新增 physical/access.c 枚举四个成功全原生合成模型中实际观测到的 MMIO 地址与读写方向，包含 CE24 尾部。1197 个不同地址，1588 个地址/方向对。压缩控制器、PHY、PLL 和 AUX 分组，同时不丢失逐通道权限。并不隐含 DRAM、UART、DSU 前置流程或 SRAM 工作区权限。拒绝未观测地址、未对齐地址、>32 位 MMIO 地址以及无效方向值。这是模型推导的策略，并非对寄存器值或所有硬件分支正确性的保证。

本地 GNU 主机编译与差分检查：接受全部 1588 个已观测地址/方向对，在所有涉及的 4 KiB 页上进行的 100352 次比较与轨迹完全一致，拒绝六个无效用例。未执行实机 DDR 访问。

导入 V36 后复现：
    DDR1848_TRACE_DIR=/tmp/ddr1848-traces sh tools/check-ddr1848-native.sh
    python3 boot/ddr1848/physical/test_access.py /tmp/ddr1848-traces

历史原生审计仍使用 Clang 进行仅链接步骤；权限测试使用主机 GCC。实际 DDR 固件将使用 GNU AArch64 GCC、ld 和 objcopy。需要将该策略绑定到具备异常报告的实机后端，并为冷启动状态、UART、SRAM 和临时 DRAM 提供独立的受限访问路径。尚无可启动镜像。
