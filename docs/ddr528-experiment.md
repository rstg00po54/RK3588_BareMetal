# DDR 528 MHz 对照实验

原厂 DDR v1.18 初始化后实测 v0.6 时钟基线：
四通道 APLL CON0=0x4d CON1=1 CON2=0xffff0000 CON6=0x9c00。
BPLL CON0=0x82 CON1=0x41 CON2=0xffff0000。
BPLL CON6=0xc000（CH0/1），0xbc00（CH2/3）。
全部四通道 CLKSEL_CON00=0。
标称 DDRPLL 输出计算（24 MHz 参考，参考频率倍增）：APLL 3696 MHz，BPLL 3120 MHz。对应 LPDDR4X 时钟目标 1848 和 1560 MHz。这是解码后的标称设置，不是实测频率，也不能证明非活动 PLL 正在运行。

从仓库根目录运行 bash tools/build-ddr528.sh。使用 SDK ddrbin_tool 及模板，仅修改本地副本（LPDDR4/LPDDR4X F0=528、boot_fsp=0、dfs_disable=1），检查回读并打包未修改的 v0.6 载荷。若工具输出不同参数名或拒绝修改，脚本停止；报告输出，不要绕过验证。复位进入 MaskROM，仅用 db，不写 Flash。
采集原厂启动日志，再在 usbstart 前运行 ddr、ddr0..3、ddrclk0..3。失败时断电并使用原始 v0.6 Loader。原厂二进制、SDK 与 v0.6 源码未改动。
这不是独立 DDR 实现。作者尚未验证构建及硬件运行。参见 reference/rkbin/tools/ddrbin_tool_user_guide.txt。
