# 固定 528 MHz 第二阶段实验

适用范围为已经观测到的四通道、单 rank LPDDR4X 板卡
（MR8=0x12、row16、col10、宽度类别 1），不提供通用 DDR 支持。

## 证据与验证
- 新的独立离线指令解释器 tools/ddr-v118-second-trace.js
  执行原厂 v1.18 机器字。首次隔离路径与此前基线一致：
  641/497/436/313 步，控制器/电气/PHY 访问次数为 68/32/43。
  使用实测几何结构，固定 528 MHz mode1 的重新生成/CTL/电气/PHY：
  570/497/436/310 步，66/32/43 次访问。
  提交 ACK 由脚本提供，并非芯片实际响应。
- 隔离 mode1 的差异：省略初始 C+280 bit29 写入，MSTR 为
  01080002，PHY+4 清除 bits29:28（已测试初始值 0、全一、789606c0）。
  89dc 的 mode 参数分别在 8bc8、8e18、8e68、9030 从栈加载：
  对应控制器、PHY 时序、打印，以及 MR22 前额外的 MR14。
- second528.c 与实际底层 C 实现的原生 C 测试：
  四通道有序模拟成功，776 次写入、482 次读取；
  40 种注入的阶段/通道故障及 4 种输入拒绝测试 PASS。
  原生规划器回归：1159 种输入拒绝测试 PASS。
- 本地用于实机镜像的源码从仓库内容重建，并通过 Git blob SHA 验证，
  并非全新克隆。使用实际冷启动特征值及 MR14 诊断的
  Clang AArch64 + LLD 构建为 32420 字节。默认锁定镜像为 30100 字节。
  两个 ELF 均无重定位、BSS 大小为零、预留 4096 字节栈。
  Clang 栈使用量：live_main 1216 字节、second528 656 字节、
  规划器 128 字节，第二阶段路径各底层辅助函数均不超过 128 字节
  （并非穷尽的动态栈证明）。
  锁定版 main 的反汇编显示不调用 probe 或 second pass。
  本地环境没有 GNU 工具链，GNU 构建未经测试。
- 带特征值的构建仅用于明确执行全新冷断电重启的情况。
  它重新执行首次探测，仅在全部四通道匹配实测几何结构时接受第二阶段。
  回读检查 MSTR rank、STAT、两个控制器映射字、DFISTAT、
  PHY 模式位和 PHYREADY。不执行全局通道映射写入、最终训练或 DRAM 地址访问。

## 板卡测试

从 ddr528-live-probe 分支构建，使用此前已审核的
/tmp/rk3588-ddr528-cold.h：
    make -f boot/ddr-second-live.mk -j$(nproc) LIVE_CPPFLAGS='-DDDR528_COLD_SIGNATURE=\"/tmp/rk3588-ddr528-cold.h\" -DDDR528_MR14_DIAG'
完全断电，通过 CODE471 加载纯 SRAM Monitor，执行 timerinit、
usbstart，随后：
    sudo sram-usb run out/sram-ddr-second-live/ddr528-second-live.bin
查看 second rc=0、second stage=0x11、second channel=4、
second readback faults=0。紧凑轨迹 0x200+stage 标识第二阶段。
USB 与此前实验一样停止。不要在部分配置的硬件上重复执行。
冷启动特征值不能独立证明 POR。

整个 89dc 第二阶段尚未在一次连续的原始指令运行中完成差分模拟。
C 序列复用已经实机测试的第一阶段顺序，并结合解码出的差异。
原厂未经修改的第二阶段频率为 1848，此处有意不使用；
与原厂基线之间剩余的时序差异尚未解释。
即使轮询有界，MMIO 事务仍可能挂起。
在最终训练、全局映射或 RAM 访问之前，目前需要进行真实硬件测试。
main 分支未改变。
