# DDR v1.18 首次 LPDDR4X 训练/探测扫描（41b8 mode 0x10）

原厂二进制 SHA1 8d5e55ebf63d94618b448b79757b1f07733fd076。源指令范围复制到本地汇编，使用 clang/llvm-objdump 解码。FNV-1a32 与仓库字节核对：
41b8..49d0=21ceff52, 49d0..50bc=3a25f3f8。
无实机 MMIO、板卡访问，不宣称硬件训练成功。

## 首次调用参数

主流程 9e9c：x0=H,w1=channel,w2=0,x3=R,w4=0,w5=0,
w6=0x10,w7=1，调用者栈上第九参数=0xff。
type9 掩码为 0x18；不可在 LPDDR4X 使用。41d0 从栈读取第九参数，低字节 w23=ff。w6 是不同操作的掩码，并非标量训练模式。0x10 时 bits0,1,2,3 清零。4288,4410,4418,44ec 选择 4a0c 的延时/MR 扫描。4a40 使用 w7=1、w23=ff 进入 4a50 全扫描，而非提前辅助路径。

## 准备和恢复

B=通道 DDRCTL 基址，C=B+10000，PHY=descriptor+8。
4230 调用 3114(B)；若 C+280 bit31 未置位则置位，新增置位返回 1（否则 0），设置 C+208 bit0，翻转 C+208 bit4。
4254 清除 PHY+4 bit22，4260 清除 PHY+50 bit28，426c 置 PHY+b0 bit23，4280 对 528 MHz 将 PHY+8 bits20..26 修改为 0x800000（阈值 1199）。
成功时 4ff8..5040 清除 PHY+b0 bit23、PHY+160 bit0，调用 16c0(PHY) 与 3154(B,saved_3114_return)。
3154 仅在 3114 原先置位时清除 C+280 bit31，清 C+208 bit0，翻转 C+208 bit4。
全失败时原厂在 49b0 返回 -1，不执行恢复。新驱动必须报告失败并要求冷重启，不继续正常 DRAM 访问。

## 扫描算法（LPDDR4X 528，Bank 0，Rank 选择器 1）

4aa0 读取 base = PHY+000 & 0x3f。此前独立阶段得 PHY+000=4000500a，因此 base=10。测试冷启动合成状态下全局 image+14a04 为零。4ac0..4ad0：base 为偶数时 delta 从 2 起，奇数从 1 起。4c3c..4c74 以 2 递增至 delta>18。
每个候选：
1. PHY+a2c = (old & fffff83f) | (delta<<6)（4b3c..4b48）。
2. 预期 MR12 = B+508 低半字（4d50..4d58）。
3. 528 MHz，type!=9：dfi_field=base-3+delta（4d44..4d5c）。
4. C+c80=0; B+580=(old & ffc0ffff)|(dfi_field<<16)；通过 2730 提交；经 2dd8 读 rank1 MR12（4bf4..4c2c）。
5. MRR 等于预期时更新通过的最小和最大 delta（4b74..4b94）。

无通过（minimum=255 或 maximum=0）返回 -1。否则在 4c8c..4cb8：
  chosen=min(minimum+2, maximum,18);
  if ((base+chosen)&1) chosen--;
这不是中点或最长连续窗口；原厂考虑极值，非连续响应可能选中空隙。新驱动应在继续前复查所选样本。
4ce4、4cf4、4d34 最终更新：
  PHY+a2c same RMW with chosen
  PHY+688=(old & fffffe1f)|100
  B+580 DFI field = base-3+chosen
  commit via 2730.
4d40 调用 1e48(T,H,ch,0,ff)；频率<=799 时 1e54 直接返回 0，不执行复杂训练过程。随后 44f0 跳过 bit3，恢复路径返回成功。

## 实际受限离线实验

扩展本地 /tmp/emu_elec.py 框架，加入 41b8、3114/3154 辅助函数、2dd8、1e48。每次扫描前运行此前生成器/控制器/电气/PHY 阶段。模拟 C+c84=1、MRSTAT 数据有效、MR 命令触发清零；MR12 值按 delta 脚本化。16c0 PHY 更新及 100f4 UART 输出显式替身。未建模真实 PHY 效果或 MR 响应。

五个用例均运行至返回：
  scenario     passes               return      selected   B+580
  window       6,8,10,12,14         0           8          070f0204
  all          2,4,...,18           0           4          070b0204
  single       8                    0           8          070f0204
  match        8,10,12,14           0           10         07110204
  none         none                 ffffffff    (failure)  07190204

match 本地解释器共 2882 步，训练阶段 188 次 MMIO 访问。match 产生与原厂 528 MHz 初始化后板卡快照相同 DFITMG0。这解释训练如何修改时序字段，并不能确定实际板卡通过哪个窗口。早期独立 B+580=07190204。使用适当合成窗口可重现 21 个频率相关基线字中的 19 个；剩余 DRAMSET1TMG14 和 RFSHSET1TMG1 差异尚未解释。不可称为 19 个实机匹配。

## 主机 C 参考

boot/ddr_cold/ca_scan.c 根据提供的通过掩码重现候选选择，限制 base 3..48 避免字段溢出和无效几何。不操作寄存器。test_ca_scan.c 测试显式向量、全失败、无效 base、非连续窗口及 base 9、10 各 512 掩码。本地原生 cc -std=c11 -Wall -Wextra -Werror -O2 构建运行：
CA scan selection: explicit vectors + 1024 window masks PASS

剩余：实际控制器/PHY 扫描集成、MR14 写后 44f8 的 mode 0x8、MR8 几何解码、完整复位/时钟及映射序列、实机 DFI 和 DRAM 测试。本地解释器扩展尚未集成 tools/ddr-v118-interpret.py。板卡仍在 stage1，不可在硬件独立执行片段。
