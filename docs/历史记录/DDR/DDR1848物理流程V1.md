# 首个 DDR1848 实机 GCC 候选版本

目标板卡 SRAM 稀疏预检通过。本构建使用与 SRAM 探测相同的直接入口/EL3 异常向量/UART2 配置，代码位于第一个 64 KiB，BSS、重定位工作区、结果和 16 KiB 栈位于第二个 64 KiB。未扩大 CODE471 传输。BSS 为 NOLOAD。SRAM 测试仅覆盖六个地址，而非每个字节。

原生回调区分重定位工作区与精确的模型推导 MMIO 白名单。冷启动检查验证映射为零、STAT 与空闲状态、PLL 和四个 DSU 字；DSU 修改使用先前独立的四字序列，在正常退出及可恢复失败时恢复。UART、定时器、冷启动读取和固定映射回读操作均明确分离。未观测 MMIO 默认拒绝。
临时映射批准将四个 OS 映射字与 1174 打包结果比较，并将四个调度器大小与 0x40 比较。仅批准后、且仅在 walking-bit 阶段允许访问四个临时 64 字节 DRAM 窗口。回读属于新的硬件假设；失败时报告日志，不要未经调查就关闭检查。

BB34 和 CE24 之后，低地址内存诊断对四个 4 KiB 区域（0x02000000, 0x04000000, 0x08000000, 0x10000000）执行三轮写入和验证。冷启动时会破坏这些 RAM 位置；不写 Flash/eMMC/USB，不交接或发布就绪状态，不执行原厂 DDR 二进制。几何容量不是实测容量。不可恢复异常或总线挂起仍须冷断电；异常处理程序无法保证致命异常时恢复 DSU。

仅使用 GNU 工具构建：
    sh tools/build-ddr1848-physical.sh
如果尚未准备 V36，传入现有原始压缩包（SHA256 24df553d287ea933e3587828c57ec5bb56285fd8ad2ca467334d4171a8e34583）：
    sh tools/build-ddr1848-physical.sh /path/to/rk3588-ddr-recovery-v36.zip
脚本不会安装或下载编译器。

重新进入 MaskROM，捕获 UART，然后执行：
    sudo rkdeveloptool db out/ddr1848-physical/rk3588-ddr1848-direct.bin

预期标记：DDR1848 GCC DIRECT V1, TIMER PASS, COLD PASS, DSU PASS,
STAGE/CH/SUB, TEMP MAP READBACK PASS, BB34 MAP PASS, CE24 PASS,
LOW DDR ROUND PASS (0/1/2), DDR1848 DIAGNOSTIC COMPLETE。
失败时报告完整日志并断电重启。不要执行 ul/wl/erase。

验证：主机 GCC -fsyntax-only -Wall -Wextra -Werror 对完整 V36/当前原生源码及新后端通过。当时助手环境未安装对应交叉 GCC 工具链；GNU LTO 链接大小、最终 boot_merger 输出与板卡 DDR 行为尚未验证。链接断言失败时提供链接器错误；不可放宽 CODE471 或第二槽的 64 KiB 限制。
