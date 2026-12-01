# 固定 528 MHz 原厂后期扫描检查点

仅离线。原厂 v1.18 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365。
使用 --main-528 --main-complete --audit 再次执行原厂主流程。
142309 条解释指令、7640 次 MMIO 写入，在理想模型中返回 0。
审计记录实际存储指令 PC 与调用参数；启用审计不改变任何 7640 个地址/值对。

第一次 DDR 写入后，[3704,7600) 为四次重复，每通道 974 次写入。通道 0 的零基半开区间：
  [3704,3708) ccb4 暂停
  [3708,4000) 第一扫描，含 a3a4 处 15 次 mask10 调用
  [4000,4014) acdc mask10
  [4014,4512) 第二扫描，含 b62c 处 15 次 mask10 调用
  [4512,4673) b6d8 mask18（161 次写入）
  [4673,4678) cd78 恢复
通道 1/2/3 分别按 +974/+1948/+2922 索引重复。
此路径所有 128 次 41b8 调用的末参数 w7=0。
124 次 mask10 调用仅执行共同入口/退出（该模型状态每次 14 写），不是此前 CA/MRR 扫描主体。
两次扫描在此轨迹均使用 15 个候选编码：
  0200 8200 10200 18200 20200 28200 30200 38200
  0a00 1200 1a00 2200 2a00 3200 3a00
第一次改变 PHY+b48/b4c，第二次改变 PHY+b00..b3c。
这是单一路径候选值，不是安全实机常量。观测获胜项取决于所提供的合成样本。
原厂扫描之后：
  [7600,7618) bb34 最终映射
  [7618,7622) 四通道 +24 高字写入
  [7622,7640) ce24（18 次写入），随后返回。
本检查点未新增实现最终 40 次写入。

## 已恢复模块及实际测试

post528_scan_boundary.c：ccb4/cd78 保存/禁用/恢复及固定 528 mask10 共同入口/退出。LLVM 反汇编实际原厂指令。原生 GCC 针对四通道地址映射分别验证 4+14+5 次有序写入与参考值一致（共检查 92 次写入）；超时和错误通道保护 PASS。裸机 AArch64 clang 目标文件 2688 字节。精确本地 Git Blob SHA 与远端匹配：
 acde0c42c7e347f3b2d830651296776100a1afc3 源码
 99636c3b4ed79874cda6ce2d9c84ddeca9e12ebd 头文件
 fe0837d97f2b6811e30a77de814b4e5abce87cdf 测试

post528_scan_score.c：原厂第二扫描 b64c..b6ac 循环。每侧从 8 个打包字读取低/高 10 位样本，计算无符号 32 位 (a-b)*2，与保存的 16 位评分严格大于比较，更新时截断至 16 位，存储细/粗延时字节。刻意保留下溢以实现指令等价，并未确定其物理意义。四次独立原厂指令运行（384/336/369/384 条指令）生成 64 个预期 lane 记录；原生 GCC 全部精确匹配。AArch64 clang 目标文件 992 字节。已验证源码/头文件/测试 Git 哈希：
 7f4f371f0d9d8c16134e866ad8533ad19450a2e7
 c2fa9419360fb5c1c55a8b8752f51e88f63db4d5
 a84fcceea736fed0021240fa1b07f1bc534a91fb
原厂循环可通过 analyze(blob,{score:{a,b,old,fine,coarse}}) 复现。

    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete --audit
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_boundary.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_scan_boundary.c -o /tmp/test-boundary
    /tmp/test-boundary
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_scan_score.c boot/ddr_cold/test_post528_scan_score.c -o /tmp/test-score
    /tmp/test-score

仍缺：第一扫描结果选择、两个完整扫描循环及回读来源、逐 lane 最终应用、w7=0 组合 mode8 入口、完整原生连续轨迹、完整固件链接及实机验证。所有新模块仅离线、未链接。没有证据证明遗漏后期扫描是此前数据损坏的原因。不要求新板卡测试。
