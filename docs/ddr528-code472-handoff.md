# RK3588 原厂 528 MHz CODE472 交接检查点

2026-11-30 UART 日志确认修改后的 v1.18 CODE471 选择 LPDDR4X 528 MHz，检测到四个各 1024 MB 的通道，打印通道哈希掩码 0x20/0x40 和 Bank 掩码 0xa00/0x1400/0x2800/0。这与重建系统映射一致。DQS/DQ 的 `l0` 字符串作为原厂原始输出保留，此处不推断含义。

日志没有 `[BUS] VENDOR REFERENCE` 或 CODE472 入口标记。rkdeveloptool DownloadBoot 实现先以请求 0x471 发送每个 CODE471 条目，再以 0x472 发送每个 CODE472 条目。因此 DDR 输出仅证明 CODE471，不证明诊断程序执行。

之前打包脚本错误地用自定义诊断替换 `FlashBoot`（存储 Loader 使用的 SPL）。该字段并非 CODE472 条目，必须保留 `rk3588_spl_v1.13.bin`。新脚本保留该字段，并在允许使用前核对实际打包的 CODE471/CODE472 条目，包括 2 KiB 填充和 Rockchip RC4 变换。

原厂对照诊断现有独立 CODE472 入口，在检查 EL3 与 4 KiB 对齐之前打印 `[ENTRY] CODE472 start EL=<n>`，再在只读寄存器探测前打印 `[ENTRY] EL3 ready`。区分三种情况：
- 无入口标记：CODE472 未启动，或交接时 UART 不可用；
- 有入口标记及 EL 不匹配/对齐信息：入口已启动，但 BootROM 交接上下文与假设不同；
- EL3 ready 及 BUS 日志：诊断已到达探测。

仅对 RAM-only 诊断 Loader 使用 `rkdeveloptool db`。禁止使用 `wl`、`ef` 或将生成文件写入 Flash。采集 UART 与主机终端输出。本修订未进行新实机运行。
