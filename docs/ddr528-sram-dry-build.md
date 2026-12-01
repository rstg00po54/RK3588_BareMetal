# 集成固定 528 MHz SRAM 模拟构建

这是空跑镜像，不是 DDR 加载器。所有内存和 MMIO 操作均使用驻留 SRAM 的
模拟状态。不访问目标总线，不改变 DDR 权限。
不要用它初始化物理内存。

仅通过回调工作的 main528_flow 模块集成清理、探测、第二阶段、
四次第二阶段后的训练调用及 AFC/B4 更新、50bc、walking 测试、
四通道后期扫描，以及最终映射/交接回调。
阶段准入检查在该阶段 I/O 前拒绝；失败时停止序列。
原有实机诊断 makefile 和入口保持不变。

根据本地恢复的源码文件实际进行的干净分阶段构建：
    make -f boot/ddr528-dry.mk -j8 check
Clang 17.0.0，目标 aarch64-none-elf，LLD 17.0.0，原生 GCC 主机测试。
最终填充镜像：59556 字节，距离 64KiB 上限还有 5980 字节。
ELF 段：text 0x893c、rodata 0x874、data 0x60、bss 0x4690、
stack 0x1001（包含一个标记字节）。栈顶 0xe8a0，
镜像末尾 0xe8a1。无未定义符号或 ELF 重定位。
该精确工具链与构建的二进制 SHA256：
521fdb6eb06a878535546dad72f2bbe4b7cea497136c1e8cc4207bd14d6268e7
本次构建的状态符号位于 0x9210：528d0001 运行中、528d0000 成功、
528d00ff 断言失败、528d00fe 异常。
未执行目标 ELF。原生执行不等于目标平台执行。

主机测试：
  model 0 writes 7692 hash 4441b9bf gates 14 regs 809
  model 1 writes 7692 hash e99fb26f gates 14 regs 809
  14 gate fault injections PASS
两个完整原生输出流均与此前连续原生测试日志逐字节比较。
准入失败检查精确核对之前的写入次数，并确认不执行后续阶段或发布。
continuous-native-checkpoint 所述的 52 次额外写入仍然存在。
占位交接缓冲区及显式预置的最终回读状态仍然存在。
这验证了软件组合，而非物理行为。

上传的 Git blob 哈希已与本地测试源码核对：
 main528_flow.h 0a8f46a60534d830d40488bbd2d36b1e79517ac6
 main528_flow.c 581e3a5c9837071be4f0af6fd7055c1fa450b2e6
 main528_dry_entry.S b7ebbae040c93e4e0ac79022260495d5cc7346d7
 test_main528_flow.c e45d66b1e57180578e0a99ac4afc47d3462113fc
 boot/ddr528-dry.mk 5980b823f6948b4b74625b59a050fb96649ad7c3

剩余工作：实现带逐阶段访问白名单的物理后端、确定冷启动来源及真实
定时器/屏障/异常语义、解决临时窗口及实际交接载荷问题，
在正确状态下验证 AFC/B4 和额外脉冲分支，完成物理构建的完整链接及独立栈审核。
本次不要求板卡测试。
