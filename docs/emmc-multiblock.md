# eMMC CMD18 多块 PIO 读取试验

`-DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON` 在已验证 HS SDR 基线增加 CMD18 + SDHCI Auto CMD12，2–128 块一次请求，单块仍使用 CMD17。使用已有 64KiB DDR 读缓冲及哨兵，只有全部数据和 CMD13 TRAN 状态确认后才交给 USB；异常不重试、不返回部分数据，禁用存储访问。检查块数、R1、Auto CMD 错误及总线空闲。仅 RAM-only / 用户区读取，无存储写入。默认关闭 CMD18，以保留原单块路径。

先 `make emmc-model`，然后新建构建目录编译；运行中的 Loader 可用 `tools/hotload-ddr.py build/emmc-multi/bin/code472.bin --run` 更新。对 LBA 0 起 1024 扇区与已知镜像做 SHA256 对照，日志 cmd18 read ticks 为单次 eMMC 读取的 24MHz 计数器差（不含 CMD13 与 USB）。如果传输异常，停止测试并断电恢复，不自动重试。尚未实机验证。
