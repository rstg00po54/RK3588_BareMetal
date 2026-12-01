# 集成首次 LPDDR4X 528 MHz 探测

新增仅主机入口 cold_probe528()，链接 cold_first528()、cold_train528_ca()、cold_train528_mode8()、MR 命令及 lp4x_geometry528()。根据本地 postmain.o/geomnext.o 反汇编及仓库字节重新核对主流程顺序。固定 type8、第一轮、四通道、528 MHz。无实机 MMIO 后端、实际内存访问或固件修改。

first528 成功后每通道：
- 9e9c CA 扫描。
- 9f9c 仅通道 0：读取 MR14 Rank 掩码 1，reject 5d（原记录措辞）。
- 9f3c 从控制器 B+50c 低字节写 MR14 Rank 掩码 3。
- 9f6c 操作掩码 8 训练。
- 9ff0..a018 PHY+4 bit5、PHY+10 bit9、16c0 脉冲、清除 bit9。
- a06c 读取 Rank0 MR8，保存并清零 C+180。
- a120..a178 比较 Rank 掩码 1/2 的 MR12、MR5、MR14，首次不匹配即停止。
- 全匹配时读 Rank1 MR8，若位宽类别不同则有条件读取 MR0，随后解码几何。
- 成功时恢复 C+180，存储候选位并继续。

原厂重试/回退行为有意改为终止错误；部分失败需要冷重启。几何结构为现有简化原始解码器，而非完整原厂 R 对象。Rank 比较可能别名，MR8 值未独立验证。candidate_mask 标识完成的探测，而非已验证实物 Rank 或可用容量。不尝试第二轮初始化或最终映射。

## 实际测试结果

在本地重建 /tmp/rk-regression 树编译运行：
    make -f boot/ddr-cold-host.mk clean test
全部 11 个原生测试程序及此前摘要夹具通过。新输出：
    probe528: scenario 0 candidate mask f, 1876 writes, 1363 reads PASS
    probe528: scenario 1 candidate mask f, 1956 writes, 1463 reads PASS
    probe528: scenario 2 candidate mask f, 1972 writes, 1483 reads PASS
    probe528: 30 injected failures + invalid argument PASS

场景 0 单 Rank 候选（首次 MR 比较不匹配）；1 匹配双 Rank 候选；2 位宽类别不同且 MR0.bit1 允许。所有 MR 响应与训练样本为脚本化。测试检查顺序、通道 0 MR14 预检、条件 Rank 读取、结果掩码及 C+180 恢复。30 个故障用例：四通道七阶段、MR14 拒绝、不兼容几何。此前 first528 测试覆盖 40 个初始阶段失败。整个链路通过模拟测试，并非完整原厂指令差分重放。

已核实仓库 Git Blob 哈希与本地已测文件匹配：
probe528.c ce67646317b2e8337db445bb129eb1ebd95b1cf5
probe528.h c5e5c419a04282568da06645bdd8e273b8316c31
test_probe528.c ad6d225dbf08462cdd72158c075dd17469125b2a
lp4x_geometry.c 428bd42379fc04a3cd119c8e453e86b0485e99ac
lp4x_geometry.h 8e95da920b70e00b224e4b94f96058f044ec4f72
boot/ddr-cold-host.mk d010709de697e90cf441498b3201c1ecb6d654ff
Makefile 唯一本地差异为开头注释，现已协调。其余回归源码树为此前重建副本，不是全新完整 Git 检出。

## 后续条件

推导并验证依赖几何的第二轮映射和时序生成；不要假设模拟几何就是板卡几何。实机测试前需要冷启动保护和有界诊断 SRAM 应用。实际 PLL/DFI/PHY/MR 行为及 DDR 读写稳定性尚未验证。本轮不要求板卡操作。
