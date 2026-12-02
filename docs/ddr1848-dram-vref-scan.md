# 1848 MHz DRAM VREF 扫描片段

新增 vendor1848_scan.c，组合已有的 9270 边界计算、93a4 电压设置、V36 adjust_3af4 输出缓冲区模式及七点选择器。范围：原厂 adc0..afc8，type8，1848 MHz，单 Rank。调用者必须已进入后期暂停状态。并非完整后期通道实现或实机后端。

原厂以当前电压 +/-100 为中心，从高到低按 10 的步长扫描，并在相同的 10 单位网格上限制到边界内。每次迭代广播 MR14/MR15，清零 12 字节记录，调用 3af4（phase0 为 NULL，phase1 为输出指针），若所有相关测量字段非零，则保存请求值（不是量化后的返回值）。评分前恢复起始电压。本选择器在诊断中保留无效行，并压缩有效索引以保证选择结果一致。有效行不足 7 个时拒绝，而不是允许原厂无符号下溢。超时即终止，不再执行 MRW。未实现选定电压应用、PHY VREF 阶段、MR 影子更新、后期恢复或发布。

实际本地验证：
- 使用 oracle 目录中与 unified 相同的 adjust_full/apply/sample 源码副本，重新运行用户 V36 oracle/test_full.py：1728 个用例、78008 个有序 MMIO/辅助函数事件、433/433 条不同指令，503 个拒绝样本；有界超时通过。
- 使用实际 V36 dfs_native_call 与 adjust_3af4 的新原生 C 扫描测试：48 种场景（4 通道 x 4 Bank x 3 种响应模式），28592 次回调读取、22640 次写入。正常 21 个候选项、恢复后拒绝零有效候选项、立即超时。合成模型正常情况下使用固定非零样本，因此严格平局规则选择第一个中心（490）。
- 新模块 AArch64 裸机编译通过。
- GitHub 新源码/测试文件哈希与本地已测试文件一致。
- 尚未对该组合扫描完成原厂完整指令轨迹比较；无 1848 实机测试，未修改现有 528 固件。

通过 tools/import-v36-high.py 准备好 V36 后复现：
~~~sh
S=out/ddr1848-model/unified/src
D=boot/ddr1848
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$D/vendor" -I"$S" -I"$D" \
 "$D/tests/test_vendor1848_scan.c" "$D/vendor/vendor1848_scan.c" \
 "$D/vendor/vendor1848_set.c" "$D/vendor/vendor1848_voltage.c" \
 "$D/vendor/vendor1848_vref.c" "$S"/*.c -o /tmp/vendor1848-scan-test
/tmp/vendor1848-scan-test
~~~
下一步：恢复前置 PHY VREF 阶段与最终 Rank 电压应用/MR 影子逻辑，接入原厂高频后期训练，并与连续解释器对比。
