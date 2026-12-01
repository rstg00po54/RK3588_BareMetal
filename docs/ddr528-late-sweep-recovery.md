# 后期双扫描恢复

原厂 v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365。
仅限固定 528 MHz type8、单 Rank、四通道板卡。无目标 I/O，未链接实机镜像。

第一评分循环 a3c8..a45c、aca0..acb0：分别求和 8 个低或高 10 位样本差值，按 16 位取模。仅在无符号评分严格大于保存评分时替换记录。记录：低字节为细延时、下一字节为粗延时、上半字为评分。五个原厂指令向量，原生 GCC 测试 10 个精确分组记录，覆盖旧评分拒绝、平局、无符号回绕。第二评分使用先前恢复的 b64c 循环（逐 lane 两倍差值，截断至 16 位前进行 32 位无符号比较）。

第一扫描：使用 fffc45ff 保留掩码、OR 200 初始化 PHY+b00..b44。枚举细/粗延时 0..7，跳过两者均非零（15 个选项）。每个候选写 b48,b4c，脉冲 bit24 并调用共同 mode10 外壳。按原厂交错 lane 顺序读取打包 A/B 样本。应用独立选定的两个分组记录并脉冲。
第二扫描：对 15 个候选各用 fffc47ff 保留掩码写入 b00..b3c 的 16 个 lane 参数，执行脉冲及共同外壳。逐 lane 选择，写入 16 个选中值并脉冲。两个循环使用实时读取回调，不重放固定结果。调用者必须建立暂停上下文。

实际原厂运行：零样本模型及 scanSamples 模型，后者仅在评分加载 PC a3e4/a3e8/b664/b668 提供候选相关合成 lane 值。两模型原厂均返回 0，7640 次 MMIO 写入。原生测试本地使用 GCC -O2 -Wall -Wextra -Werror 编译。每模型原厂 804 个 CH0 地址/值对以无损字典编码导出，本地解码并与原生轨迹文件直接比较。两次精确序列比较均 PASS（1608/1608 地址/值对）。
第一次 292 写，中间外壳 14 写，第二次 498 写。FNV1a32 哈希：
zero 587ecf01 / 63f7e74d / e7fd134d;
vary b28cb131 / 63f7e74d / 60823785.
合成选中分组均为 18200，选中 lane：
10200 18200 20200 28200 30200 38200 a00 1200
28200 30200 38200 2200 2a00 3200 3a00 20200.
明确不是实际芯片设置。
AArch64 clang 裸机目标文件 2904 字节，最大自身栈帧 192 字节（非完整调用链）。原生与交叉构建独立于完整固件。已上传 Git Blob 哈希匹配：
post528_scan_sweep.c ca6561eef2ed3f0b8e09d33d199adc73cd0cf96a
post528_scan_sweep.h 8277c25a03e33d8eafb1e952af3d54a5cea8021e
test_post528_scan_sweep.c d673758d637031063b8e59a5f388f18c23a43d6e

    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_sweep.c boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/post528_scan_score.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_scan_sweep.c -o /tmp/test-sweep
    /tmp/test-sweep
    node tools/ddr-v118-sweep-compare.js

仓库 Node 运行器已编写，但未在同一检出中端到端执行；原厂与原生轨迹已通过无损导出本地实际比较。当前精确扫描测试仅覆盖 CH0，未覆盖全通道、任意初始状态或实机。剩余后期通道路径：4 次暂停写、804 次扫描+中间写、161 次 mask18/w7=0 写、5 次恢复写。边界片段已有独立测试。161 次写入路径与完整 974 次写入通道编排尚未验证。最终映射/ce24 与完整冷路径差分、完整链接和芯片验证仍待完成。不要求新板卡测试。
