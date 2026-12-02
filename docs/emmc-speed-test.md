# eMMC 高速 SDR 只读试验

基线 aa218d5，默认 375kHz/8bit 保持不变。CMake 选项 EMMC_SPEED_TEST：0 原基线，1 24MHz legacy SDR，2 先 24MHz 后 CMD6 HS_TIMING[185]=1 和约 49.5/50MHz HS SDR。源时钟使用已有原厂 CRU 配置，HS 档先检查 GPLL 参数；实际频率未独立测量。每一阶段检查 CMD13、EXT_CSD 稳定字段及 LBA 0–7 的 4096 字节与原 375kHz 参考逐字节相等。失败禁用存储服务，保留 USB 热载；断电冷启动恢复。无用户区写入、擦除、分区选择、HS200 或 DMA。

先验证档位 1，断电后再验证档位 2。使用 tools/direct-boot.py 下载两个原始镜像，检查 UART 日志，再用 rkdeveloptool rl 0 1024 和历史 SHA256 比较。没有独立板卡测试前不得标为稳定；当前仍使用 CMD17 单块 PIO。

## 实机结果（2026-12-02）

档位 1 和 2 均通过，24MHz Loader 在线热更新至 HS SDR Loader 后，HS_TIMING=1，估算 49.5MHz；1024 扇区 SHA256 与原始基线相同，耗时 0.437s（约 1.14 MiB/s，端到端）。此后新增可选 EMMC_MULTI_READ，见 [CMD18 试验](emmc-multiblock.md)。
