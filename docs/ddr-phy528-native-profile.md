# 原生固定 528 MHz 首次探测 PHY 配置

本轮将此前解释执行的 32a0 与 6aac/6214 路径转为独立 C。原厂 v1.18 二进制 SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。无实机 IO 后端、板卡操作或 Monitor 修改。

## 实现

boot/ddr_cold/phy528.c：
- cold_phy528_electrical：32a0 固定 type8、528 MHz、FSP0、初始探测几何、原厂电气输入。立即提交确认时 16 次写入、16 次读取。两次提交均有限等待。
- cold_phy528_timing：6aac 封装 mode0、6214 固定 type8/FSP0 时序路径。22 次写入、21 次读取。MR 字段打包使用注入的实际已配置控制器时序 Bank 读取，不复制训练后快照。

代码保留有序 RMW 及对同一寄存器的独立操作，包括冗余读写。PHY 时序值针对已知 P/T/H 与初始几何专门化，不是通用电气表生成器，不支持第二轮几何和其他频率 Bank。

## 原生差分验证

本地 /tmp/phy_diff.py 复用受限指令解释器（/tmp/emu_regen.py 源码）执行 6dc4 和 5e38，再以 64 种不同合成 PHY 初始 Bank（全零、全一、62 个确定性随机 Bank）启动 32a0。6aac 接在 32a0 后，保留模拟寄存器状态。每用例产生 75 条访问记录。控制器 Bank 值固定为首轮探测配置，提交确认由脚本生成。原厂解释器执行 CH0；CH1..3 的预期地址通过已确定的控制器及 PHY 步长转换。

原生 C 与预期轨迹逐字节比较：256 个用例、19200 次有序读写，cmp PASS。独立测试覆盖两种提交超时分支及无效通道参数。未验证硬件副作用或时序。
夹具 SHA256：
input 5e71e7b24bcaa25b98ab0a0756f318c1b1f42e67643b03fb1d23042ab222a044
output 90a32da59b04ad63675070d1c780db3192de3741224a173f367bac1fbf54725e

可复现夹具测试为 test_phy528_vectors.py；将 C 轨迹与保存的参考摘要比较。原始部分指令解释器已本地执行，完整二进制参考封装尚未集成测试。

## 回归

在本地重建源码树中：
  make -f boot/ddr-cold-host.mk clean test

七个原生测试均以 -Wall -Wextra -Werror 编译。此前 DFI、切换、CA 选择、几何、posttrain 和 CTL528 测试仍通过。新增输出：
  PHY528: 256 cases, 19200 ordered MMIO accesses match oracle fixture; 2 commit timeouts PASS

## 集成边界

电气及时序函数有意分开：原厂序列在 32a0 与 6aac/6214 之间安排地址映射设置、释放复位及其他控制器操作。差分夹具单独测试这些函数，而非完整 89dc。此结果不能批准执行完整目标板序列。下一步：原生训练扫描、Rank 探测、全通道时钟/复位序列、第二轮与实机验证。
