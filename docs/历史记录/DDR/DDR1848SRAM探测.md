# DDR1848 SRAM 布局预检

原厂 v1.18 LP4_1848/LP5_2400 二进制 8d5e55ebf63d94618b448b79757b1f07733fd076 大小 75320 字节（0x12638）。入口偏移 0x0c 加载 0x38 处的地址常量，等于 0xff001000。通过 0x10 的 BL 读取自身 PC 并比较按 256 字节对齐的地址。成功时 0x34 跳转到 0x10530。它在现有 SP 上压栈寄存器，入口未设置初始 SP。ROM 提供的精确 SP 尚未确定。

若连续加载，原厂镜像范围为 0xff001000 至 0xff013637（含端点）。physical528-link.ld 与 pack-ddr528-direct.py 的 64 KiB 限制是本地已验证的策略，并非已证明的物理 SRAM 上限。保留该限制；分离代码/状态布局不需要扩大 USB 传输。

此独立 SRAM 诊断使用先前的直接 UART2 设置、EL3/MMU/Cache 检查、异常向量及有界 UART 轮询。保存两个槽内相同偏移的六个位置，同时写入不同值，回读，逆序恢复并验证。不访问 DDR 寄存器或 DRAM，不写存储。活动镜像及栈结束于第一个测试字之前。这是稀疏检查，不证明所有字节或总线事务，可能发生总线挂起。仅限全新冷启动，每次测试后断电重启。

在仓库根目录使用固定 528 项目相同的 GNU 交叉工具链（aarch64-linux-gnu-gcc、ld、objcopy）构建。CROSS_COMPILE 可覆盖前缀；此探测无需 Clang/LLD：
    sh tools/build-ddr1848-sram-probe.sh

冷断电进入 MaskROM；发送前打开现有 UART 终端：
    sudo rkdeveloptool db out/ddr1848-sram-probe/rk3588-ddr1848-sram-probe.bin

预期：DDR1848 SRAM PROBE V1, SAVE and WRITE addresses,
SRAM SPARSE PASS, NO DDR INIT; POWER CYCLE。
失败时发送完整 UART 日志。不得不经断电直接重试。禁止 ul/wl/erase 或其他存储命令。

历史本地 clang/LLD 构建（切换 GCC 之前）：ELF 入口 0xff001000，VBAR 0xff001800，栈/镜像结束 0xff003510，二进制大小 5392 字节。
SHA256 ced5fbfc7953060e2e2ef647b29b771636658e5ed512961f63defdbb467f704d。
当时此处未使用已安装 AArch64 GCC 运行新 GNU 构建封装；GNU 输出大小/哈希可能不同。此处未执行真实 boot_merger 打包；实机测试待完成。原固定 528 构建未修改。
