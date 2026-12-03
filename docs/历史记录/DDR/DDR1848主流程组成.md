# DDR1848 主流程编排：默认限定路径

组合现有 V36 衍生前缀、MR5 命令、50BC 临时映射、walking-bit 测试、四通道各自的后期训练阶段和最终 BB34 映射适配器。在 B520 之后停止，不发布 DDR 就绪状态或交接。

原厂默认 header +0x40 字为 0x0d680000：bits 21/22 置位，bit23 清零。H+F8、H+100 为零。AB0C 读取 CH0 Rank 1 的 MR5；即使原厂仅用于 UART 输出，也保留该命令。type8 时 AB44 分支绕过 26F0。ABE4 执行 walking-bit 测试。A250..A268 推导 VREF 标志；A298..B1AC 循环处理后期通道。B1B8 直接跳转到 B4E0，B51C 调用 BB34。其他路径（含备选 VREF 标志、恢复/重试及诊断打印）有意未复现。A23C 的原厂全局 R 指针发布改为显式重定位 R 参数，不写原厂绝对地址暂存区。不宣称连续原厂指令等价。

主流程仅通过回调实现。任何 DRAM 访问前必须显式批准临时地址窗口；这是调用者契约，而非硬件访问验证。任何错误均终止；不得重试部分初始化。最终容量由几何配置推导，不是全容量或稳定性测试。

实际本地验证：
- 18 个主流程契约用例：1 个成功、9 个阶段故障注入、2 个配置拒绝、1 个实际 walking-bit 损坏、5 个输入拒绝。使用真实桥接函数；前缀、MR5、50BC、后期训练及 BB34 为模拟。这不是全原生集成运行。
- vendor1848_main.c 的 AArch64 裸机目标文件编译通过。
- 重新运行 V36 test_main_map.py：32 个冷启动至映射模型用例（217504 个合成事件）、128 个独立映射用例。1088 + 4352 个映射 MMIO 事件与原厂 BB34 一致；映射拒绝和 MRR 故障也通过。

使用已解压（或导入）的 V36 源码目录 S 复现：
```sh
D=boot/ddr1848
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$D" -I"$D/vendor" -I"$S" \
 "$D/tests/test_vendor1848_main.c" "$D/vendor/vendor1848_main.c" \
 "$D/vendor/vendor1848_bridge.c" -o /tmp/vendor1848-main-test
/tmp/vendor1848-main-test
clang -target aarch64-none-elf -ffreestanding -std=c11 -O2 \
 -Wall -Wextra -Werror -I"$D" -I"$D/vendor" -I"$S" -c "$D/vendor/vendor1848_main.c" \
 -o /tmp/vendor1848-main.o
```

下一步：让真实组合回调模型运行全部模块，恢复 B520 后流程及最终交接，并在链接 SRAM 板卡镜像之前验证访问策略。固定 528 实机固件未修改。
