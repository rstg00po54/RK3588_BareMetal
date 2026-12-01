# A/B 范围测试里程碑与后期组件隔离

实机日志 2026-12-01 020821，第二次运行：flow rc 0，
late trained mask 0、bypassed mask f、scratch PASS、三轮 RANGE 通过，
每轮 reads 0x40c08、writes 0x40c00，status 528f0011，
DSU restore rc 0/pending 0。不同采样地址合计 1036 KiB。
这不代表全容量、数据保持或 DSU 恢复后的访问测试通过。

保留此前 DDR528_SKIP_LATE_TRAINING + DDR528_RANGE_TEST 基线。
新增可选 DDR528_LATE_SPLIT 与 RANGE 不兼容，要求启用旁路、
阶段诊断及经过审核的冷启动特征值。
使用现有逐通道后期 MMIO 白名单，不增加地址。
通道 0：仅 pause/resume。
通道 1：首次扫描及其内部 shell，随后 resume。
通道 2：两次扫描及中间 shell，随后 resume，不执行 MODE8。
通道 3：仅在 pause/resume 内执行 MODE8。
每个子集完成后，在全部四个临时窗口进行新数据检查。
任何回调/阶段失败都停止。累计数据不匹配次数，用于对比独立通道；
不执行最终映射或载荷。
最终准入检查无条件返回 -93；status 528f0012 表示诊断完成，
而非 DDR 初始化 PASS。
各通道物理上存在差异；如果结果不同，应在同一通道重复以确认因果关系。
完整隔离镜像尚未链接。

原生 GCC 回归：现有 20 个 retain 用例、四个子集和无效通道均 PASS。
AArch64 Clang 模块编译 PASS。已测试源码哈希与仓库核对一致：
post528_late.h 2313a9c95c45a65ea8e52e08f8804eb80230af28
post528_late_channel.c 2998689560ba55f01abcd4a2aee2228a5ee9e488
test_post528_late_retain.c 2a9e7569d797f41813f59b9a0b8b31cd3ea6ecaa
