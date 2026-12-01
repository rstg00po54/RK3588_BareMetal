# 原厂固定 528 MHz 主流程返回与 50bc 编排检查点

原厂 SHA1 26e6d5213061dde0d8cb9aceb322c4706b864365。
仅离线，无硬件访问。连续原厂指令执行使用与 --main-528 相同的原厂参数表修改。新 --main-complete 选项启用有界理想稀疏内存，测试窗口位于 0、8、16、24 GiB（每个限制为 256 MiB，存储字节上限 64 KiB）。这些是临时测试窗口，而非最终连续 4 GiB 地址。禁止用模型窗口地址进行实机内存写入。

mainComplete 实际原厂执行：
142309 条指令（含解释/替身例程分发），10226 次 MMIO 读、7640 次 MMIO 写、974 次理想内存读、944 次理想内存写，返回 x0=0。到达四个临时窗口。
DFI、MR、PLL、PHY 训练完成仍由脚本提供；高字寄存器写语义未全面建模。该模型成功返回不能验证芯片、电气训练或真实别名。
ac20 前轨迹 3704 次写入。首次写入后新增 3936 次 MMIO 写入。b92c ce24 入口在 7622 次写后；b930 返回在 7640 次写后。完整 7640 写原厂序列可复现，但不是完整原生匹配。

50bc 精确固定板卡路径：
16 次 MRR 命令写（四通道 Rank0 MR8）；
2 次 FD588088/8c 元数据写；
100 次逐通道调度器、几何、刷新、GRF/PHY 写。
CH0/1 各 26，CH2/3 各 24。
连续主流程 ab40..ab44 的全部 118 个原厂地址/值对复制至本地比较环境，与实际 GCC 原生轨迹比较，118/118 精确序列相等。输入几何拒绝保护也已测。Clang AArch64 裸机目标文件构建通过（2408 B）。
源码 Git Blob 哈希（本地与远端匹配）：
post528_50bc.c b5db0d7983e7258716a347c6643ea41eaf63449a
post528_50bc.h 9eb658723dc801faa7a70de7235b55cb974a82ec
test_post528_50bc.c 1519dedd80f25dc1a7f141d35032208adbcd3b21
post528_recovered.c 05dca1f8be22a85980b39f6f8052519a770decd9
post528_scheduler.c e90117785d8668db8ba2afd6df836f3337372ddd
posttrain.c c91d6cb06165babc947366d3b204841d5e1c8047
dfi_fragments.c 29c696fa5fa7e214794de90b8cc560c2bff866ba
固定几何元数据与时序输入针对该板卡；辅助函数不实现任意几何。额外预检读取及有界轮询与原厂不同。未链接实机，无目标写入。

复现：
    node tools/ddr-v118-second-trace.js reference/rkbin/bin/rk35/rk3588_ddr_lp4_1848MHz_lp5_2400MHz_v1.18.bin --main-528 --main-complete
    node tools/ddr-v118-50bc-compare.js

新 Node 比较运行器尚未在单一检出/运行环境端到端调用；独立原厂与本地 C 运行已精确比较。下一步优先按函数划分 3936 次写入后操作，恢复原厂临时映射/测试/最终化逻辑，重建连续原生写入前序列（含全部几何检测与 PHY 后处理）。尚无新板卡测试。
