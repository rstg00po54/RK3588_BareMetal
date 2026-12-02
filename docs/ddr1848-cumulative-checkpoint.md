# DDR1848 累积离线检查点（2026-12-01）

本检查点将累积的分组、后期入口、后期通道、桥接和临时映射片段加入 ddr528-live-probe。不修改固定 528 MHz 或现有实机构建。原厂基础二进制：8d5e55ebf63d94618b448b79757b1f07733fd076。
需要已导入 out/ddr1848-model/unified/src 的 V36。

范围：冷启动 LPDDR4X type 8，1848 MHz，四个保持原编号映射的单 Rank 通道，Bank 0。仅回调模式；没有实机后端或最终映射发布。
- A2E4 分组扫描，共 15 个候选项；CCB4 保存以及 ACB4 每 Rank 操作 0x10（不是 0x14）；后期通道适配器组合 PHY/DRAM VREF、数据线扫描、CD78 恢复。
- 门控来源：header+0xa 选择配置字组，读取 +0xc；频率 >1065 且配置 bits21/22。默认 0x0d680000 -> gate 3。适配器仅接受 gate 0 或 3，拒绝混合门控。
- ABE4 walking-bit 测试：在 ch<<33 的四通道地址上执行 128 次写入和 128 次读取。会破坏各临时窗口前 64 字节；在验证原厂临时映射及实机访问策略前禁止执行。
- 1174 纯打包、50BC 限定方案：保留中间字对；必须使用实际 MR8 值。临时调度器大小 0x40（4 GiB 窗口）并非实际通道容量。CB78/B98C 及真实 50BC MMIO 尚待完成。
- MMIO 开始后的失败是终止性的；必须冷重启，不可盲目重试。

历史本地检查：分组 5 个模拟用例和 3 个原生用例；入口 24 个用例；后期通道 120 个契约测试（训练替身与实际 CD78）；桥接 20 个门控及 7 个 walking-bit 用例；1174 共 4096 个指令差分夹具、164/164 条解码指令，44 个无效限定方案用例。AArch64 裸机目标文件编译通过。未宣称连续完整原厂轨迹对比、链接 SRAM 镜像、板卡测试或 CI 运行完成。

导入 V36 后复现：
```sh
S=out/ddr1848-model/unified/src
D=boot/ddr1848
CFLAGS="-std=c11 -O2 -Wall -Wextra -Werror -ffunction-sections -fdata-sections"
cc $CFLAGS -I"$D/vendor" -I"$S" "$D/tests/test_vendor1848_group.c" "$D/vendor/vendor1848_group.c" -o /tmp/group
/tmp/group
cc $CFLAGS -I"$D/vendor" -I"$S" "$D/tests/test_vendor1848_group_native.c" "$D/vendor/vendor1848_group.c" "$S/training_high_dispatch.c" "$S/high_train.c" "$S/training_math.c" -Wl,--gc-sections -o /tmp/group-native
/tmp/group-native
cc $CFLAGS -I"$D/vendor" -I"$S" "$D/tests/test_vendor1848_late_entry.c" "$D/vendor/vendor1848_late_entry.c" "$D/vendor/vendor1848_group.c" "$S/dfs_post.c" "$S/training_high_dispatch.c" "$S/high_train.c" "$S/training_math.c" -Wl,--gc-sections -o /tmp/late-entry
/tmp/late-entry
cc $CFLAGS -I"$D/vendor" -I"$S" -I"$D" "$D/tests/test_vendor1848_late_channel.c" "$D/vendor/vendor1848_late_channel.c" "$S/dfs_post.c" -Wl,--gc-sections -o /tmp/late-channel
/tmp/late-channel
cc $CFLAGS -I"$D/vendor" -I"$S" -I"$D" "$D/tests/test_vendor1848_bridge.c" "$D/vendor/vendor1848_bridge.c" -o /tmp/bridge
/tmp/bridge
python "$D/tests/test_vendor1848_tempmap.py"
```

下一步：实现 B98C 和 CB78，组合原厂 50BC MMIO 序列，在允许实机访问之前验证连续原厂/原生轨迹。
