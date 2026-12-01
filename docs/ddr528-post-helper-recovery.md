# 2748 / cb78 离线恢复

原厂 v1.18 SHA1：26e6d5213061dde0d8cb9aceb322c4706b864365。
原始 50bc 轨迹按实际执行写入的 PC 标注：
- 2dd8 MRR：四通道合计 16 次写入。
- 512c/5134 几何元数据；519c/51bc..51cc/5274 映射/调度器。
- c980..c9ac 调度器时序（c6ec）。
- 289c..28e0 与 2738：刷新更新/提交。
- 52b4 在 cb78 前设置 C+100=1。
- cbd0/cbe4/cc04/cc0c/cc18/cc2c/cc9c/cc7c：cb78。
该 50bc 路径是隔离的合成测试，不是完整主函数执行。

2748 使用 dec rank 密度；固定单 rank、col10、bank3、
G+0c=G+10=1 时，row14..18 对应 256..4096 MiB。
对于 type8、bank0，原始程序使用以下纳秒常量：
密度 MiB / 短时序 / 备选时序 / 长时序
256 / 60 / 60 / 130
512 / 90 / 90 / 180
1024 / 90 / 140 / 280
2048+ / 90 / 190 / 380
C+200 bit8 为 B+604 选择备选时序或长时序。
以 ceil(ns * MHz / 1000) 换算为周期数。
B+38 使用 floor(((long+7)*MHz+floor(MHz/2)+999)/1000)，
最小值为 2。B+608 字段使用短时序。保留按位 OR 语义。
528 MHz、row16、bit8=1 时：74、152、48 个周期。
row17、bit8=0 时：201、205、48 个周期，与旧的首次探测
配置常量 c9/cd/30 一致。数值一致不能证明原厂主函数在各阶段使用哪种
几何结构及标志位。

cb78 调用 b98c，随后写入 GRF+18、+4、+24、+130（奇数通道再加 4）。
C+100.bit0 决定使用 2fff2fff 还是 2fff2000。设置 PHY+e04.bit31。
cc1c 检查从 H+e8 读取的 64 位值，同时涵盖 e8/ec 两个字。
任一字非零时设置 C+180 bit9；bits7:4 和 3:0 分别根据 ec/e8
及 rank 数选择。已实现单 rank 情况，不包含双 rank。
不猜测标志位的含义。

实际离线验证：执行原始机器指令，测试 20 组刷新输入
（row14..18、bit8 清零/置位、528/800 MHz）和 8 组 cb78 标志输入
（e8=0/1、ec=0/13、C+100.bit0=0/1）。
原生 GCC 编译恢复后的 C 代码，使用原始 posttrain 公式，
与采集的原始轨迹逐一对比每次写入的地址、值、顺序（不仅比较哈希）。
全部 28 组测试向量 PASS，另有超时和参数保护测试。
原生源码文件 SHA1：
fc33801dfb20baedc5a860b1ecffa1e94a2b9701 post528_recovered.c
0dc38469bf77044e96744ce6e9359a9c27acb422 post528_recovered.h
87d2ea78207b55fdd2baa8b0bd4c5817006e23 test_post528_recovered.c
AArch64 clang 裸机编译 PASS，目标文件 2168 字节。
该目标文件未链接进实机镜像。没有实机测试。

离线运行：
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_recovered.c boot/ddr_cold/posttrain.c boot/ddr_cold/test_post528_recovered.c -o /tmp/test-post528-recovered
    /tmp/test-post528-recovered

解释器 analyze(blob,{post50bc:true,trainedDfi:true,helper:
{type:"refresh",row:16,flag:1,freq:528}}) 或 helper
{type:"cb",e8:0,ec:13,enabled:1} 返回原始写入对。
主函数实际调用位置的原始标志位与 c6ec 调度器计算仍需恢复；
随后比较完整 50bc 和 89dc。不要在芯片上重放合成寄存器数据。
实机构建没有变化。
