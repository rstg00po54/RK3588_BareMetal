# DDR528 实机初始化：只读预检与锁定式诊断

用户实际提供的 SRAM 空跑日志返回 528d0000，三个场景均为 PASS。
这证明了模拟代码可以在 SRAM 中执行，而非物理 DDR 已完成初始化。
此前 ddrstage1 的保护机制拒绝了写入，但没有打印拒绝原因。
不要重复执行 stage1，也不要根据此次拒绝推断板卡刚刚冷上电。

## 首次测试（现有 Monitor）

    make -f boot/ddr-preflight.mk -j$(nproc)
    sudo sram-usb exec out/sram-ddr-preflight/ddr528-preflight.bin

默认工具链为 GNU AArch64，与现有 SRAM Monitor 一致。
只读 ABI1 应用打印 36 次实际 MMIO 读取：OS_REG2..5、CH0 STAT、
PMU 空闲请求、全局时钟、每通道的两组 PLL 寄存器，以及四组复位、
PHY 复位和 DDR GRF 数值。检查 EL3、MMU 与 D-cache 关闭状态、
持续递增的 24 MHz 计数器。不写入 DDR 寄存器。
结果为 528e0000|faults：bit0 OS，bit1 STAT，bit2 idle，bit3 PLL，
bit4 此前复位前缀的特征值。528e00ff/fe/fd 分别表示 ABI、
CPU 上下文、定时器检查被拒绝。掩码为零仅表示候选状态，
不能证明板卡刚刚冷上电。bit4 置位也可能来自复位默认值；
在审核前采取保守拒绝策略。其他特征值也可能无法识别所有部分初始化状态。
对于当前板卡，应采集完整日志，而非重复 stage1。
直接读取仍可能导致同步异常或总线挂起；最后记录的地址是诊断线索。
本应用无法从此类挂起中恢复。

## 独立物理 MMIO 诊断

boot/ddr-first-live.mk 构建 ddr528-first-live.bin，使用真实的
volatile 32 位读写回调、有界定时器延时、区域白名单、写入前 UART
定位日志、异常日志、独立 EL3 栈与异常向量。
与 ABI exec 不同，现有 Monitor 的非 ABI run 路径会在跳转前停止 USB。
暂不要运行这个新的独立镜像；它不会重启 USB，也不会返回。
编译时默认锁定，除非提供 DDR528_COLD_SIGNATURE 头文件且与只读
冷启动快照匹配。仓库未提供真实冷启动特征值头文件。
仍须独立保证刚刚冷上电，特征值本身不能证明这一点。
默认构建不允许物理写入。可选的写入启用路径只调用 cold_first528，
完成或出错时停止，不执行训练或 DRAM 访问。
UART 日志会改变时序；时钟域故障时日志可能停止。
地址过滤器并不能证明芯片操作安全。
完整 first528 原始指令差分重放以及实机时钟/复位顺序仍待验证。

## 本地验证结果

在 /tmp/rk-regression 重建的源码树中测试，并非全新克隆：
- 原生保护测试：正常候选状态及 124 种故障组合均为 PASS。
- make clean test 后，全部 12 个原生回归可执行文件及先前保存的轨迹测试数据均通过。
- Clang AArch64 + LLD 交叉链接，无 ELF 重定位：
  只读 ABI 应用 1492 字节，无 BSS。
  锁定的独立镜像 19876 字节，未超过 64 KiB。
  仅用于测试的特征值（全零测试数据，非实机数据）构建为
  20180 字节，无 BSS，无重定位。从未执行。
- 本地没有 GNU AArch64 编译器；make 针对用户 Ubuntu 环境默认使用 GCC。
  这些新镜像均未在实机执行。
- 主机 makefile 的 Git blob：1595a0c659dc3bcb678ba591567168326dd655a2。

只读应用 SHA256（本地 Clang 构建）
e65ede4c7d48d96a13ecaccb776e1ea06dfe45ac4d1347006124df4179224092
锁定独立镜像 SHA256（本地 Clang 构建）
8bb5dc4788f308416ed3d448bd87a26ddc311b77d30207b559d84e07367208d9

下一阶段准入条件：采集当前只读特征值，在启用物理写入前建立全新冷上电基线。
不要在只完成部分初始化前缀的板卡上运行启用写入的镜像。
