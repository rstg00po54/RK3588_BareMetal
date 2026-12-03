# RockUSB 标准写入实验

基线 c73d9c7 的 CMD24/CMD25 真实写入通过。新增可选 EMMC_WL_SECTORS（默认0禁用），与 EMMC_WRITE_TEST_LBA 共同指定窗口，单次1–128块。协议参考 rockchip-linux/rkdeveloptool 的 RKComm.h / RKComm.cpp，WRITE_LBA=0x15、OUT、CDB10、subcode0、LBA/count大端。USB OUT TRB 直接写入 0x02130000，完成且长度、哨兵、CPU 状态通过后 eMMC ADMA2 读该缓冲，CMD24 或 CMD23+CMD25。检查卡用户区、写保护、HS200、cache禁用、CMD13及逐扇区CMD17读回。完整校验才返回成功CSW，失败不自动重试。读写请求串行，保留私有四块测试。无擦除和任意窗口外写入。越界请求终止 USB，不接收数据。

首次测试建议显式窗口 LBA65536、2048块（1MiB，非已知空闲区域，操作者确认后才写）。先用 rl 备份且保留原文件，创建不同测试数据，wl 写入、rl 核对、wl 恢复、rl 核对。错误后冷启动，保留原备份。禁止重要数据盘、禁止掉电；不要把测试通过理解为全盘可靠。默认构建仍为只读。当前未编译或实机验证。参考 https://github.com/rockchip-linux/rkdeveloptool/blob/master/RKComm.cpp 。

## 实机验证

08c2cbd：标准 wl 写入 1MiB 随机数据 1.341s，主机读回 SHA256 一致，原始 1MiB 恢复后 SHA256 一致。默认简洁日志及诊断命令见 [Loader 日志](../../技术说明/日志系统.md)。

## 批量读回优化

663686c 日志已实机启动验证。新增独立开关 EMMC_WL_FAST_VERIFY=ON，默认 OFF 保留 PIO 校验回退。多块写入后改用 CMD23+CMD18 ADMA2，读回到独立 0x02150000（64KiB）；源仍在 0x02130000。读回区启动时与已验证的 LBA0 128块数据做只读 DMA 自检，未通过不开放存储。读回前逐64位字取反预填，完整比较所有字节，部分块额外校验紧邻尾部64字节，保留固定哨兵、CMD13、cache disabled 检查。单块仍 CMD17；私有测试也使用相同验证路径。成功 CSW 只在校验完成后发送。失败停止存储、不重试。perf write 新增成功标准 wl 请求的 USB OUT、准备、编程（包含 DMA 和设备忙）、ready、验证、CSW、总时间及跨度；perf clear 同时清除读写统计。保持原测试窗口；待编译和实机验证。

## 配对访存与短期配置检查复用

5cee307 实机：1MiB 随机数据与恢复 SHA256 均相同。设备端214.170ms（4.67MiB/s），编程12.105ms、校验133.827ms、准备29.838ms。新增 EMMC_WL_TUNED_VERIFY=ON（默认 OFF，依赖 FAST_VERIFY）。固定 DDR 缓冲区使用 AArch64 GPR LDP/STP 每64B成对处理，不开 MMU/DCache/NEON，保留逐位取反预填及全量比较。只读启动自检附加首/中/尾错位检测。连续标准 wl 最多16笔复用一次 EXT_CSD 检查，非 wl CBW、运行应用、USB reset/disconnect、写入失败使复用失效；复用时仍 CMD13，底层状态检查、写入窗口和读回完整性不变。新增校验准备、DMA+状态、比较、复用次数计时。待编译与实机验证。

## 临时 EL3 MMU/DCache 实验

1250ad4 实机：1MiB 标准 wl 主机0.160s（6.25MiB/s），设备148.317ms，SHA256 与输入一致；校验64.345ms，其中填充22.532ms、DMA+状态8.742ms、比较32.754ms。新增独立 EMMC_WL_CACHE_VERIFY=ON（依赖 TUNED_VERIFY，默认OFF）。只在 CPU 取反填充或比较期间开启临时恒等映射与 DCache，两个固定64KiB缓冲映射为 WBWA Normal，其他低1GiB映射 Normal NC，低1GiB外不映射。不在此期间访问外设或执行 DMA。页表使用3张4KiB对齐表；关闭前清理并失效两缓冲到PoC，恢复原 SCTLR/TCR/TTBR0/MAIR 并失效 EL3 TLB。启动前检查 EL3、DAIF、SCTLR、4KiB页支持、缓存行长度；通过 RAM 取反写回、失效后重读及独立 DMA 读回自检才允许访问存储。启动错误注入比较也走缓存路径。未修改 DDR、USB、应用入口或写入窗口；失败需关闭实验开关并冷启动。此实验尚未实际编译和上板验证，性能提升未确认。

## CMD8 ADMA2 配置读取实验

cd8c5ce 实机：主机1MiB写入0.113s（8.85MiB/s），设备100.641ms；读回 SHA256 一致。校验26.591ms，准备26.009ms。新增 EMMC_WL_DMA_EXT_CSD=ON（默认OFF、依赖 TUNED_VERIFY），配置复查改用 CMD8 ADMA2 单块读，源写数据不动，使用独立校验区前512B及尾部哨兵；拒绝值预填、稳定字段和卡状态检查。启动只读自检与 PIO 配置字段比较。保留16笔复用限制及完整校验、原写入窗口。perf write 拆分配置检查与描述符准备时间。CMD8 DMA 失败停止存储并复位 CMD/DAT，未自动重试。未编译或实机验证。

## 配置检查细分与 CMD23 复用

7e51764 实机：1MiB 主机0.120s，设备108.324ms，SHA256读回一致；准备25.879ms，其中配置检查25.824ms、描述符0.051ms，CMD8 DMA 未显示明显加速。新增 EMMC_WL_COMPACT_POLICY（默认 OFF，依赖 TUNED_VERIFY）：仅复用配置的多块写入使用底层原有 CMD23 R1 READY/TRAN 检查代替前置重复 CMD13，单块和首次配置检查保留原逻辑，写后 CMD13 与完整读回不变。perf write 分离首次/复用策略耗时、EXT_CSD 传输、配置缓冲及字段检查、CMD13、最大策略检查及计时结构清零。用于确认首次延迟而不是猜测。原有窗口、缓存和错误处理不变；待编译及实机验证。

3e1558c 实机：1MiB 0.118s，SHA256一致。首次 EXT_CSD 传输25.465ms，后续15笔复用合计0.024ms；停止本轮性能优化。原厂 USBPlug 在 Windows/VMware 下未正常通信，未取得有效原厂测速。
