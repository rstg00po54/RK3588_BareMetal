# eMMC CMD18 多块 PIO 读取试验

`-DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON` 在已验证 HS SDR 基线增加 手动 CMD23 + CMD18（关闭 Auto CMD12/23），2–128 块一次请求，单块仍使用 CMD17。使用已有 64KiB DDR 读缓冲及哨兵，只有全部数据和 CMD13 TRAN 状态确认后才交给 USB；异常不重试、不返回部分数据，禁用存储访问。检查块数、R1、Auto CMD 错误及总线空闲。仅 RAM-only / 用户区读取，无存储写入。默认关闭 CMD18，以保留原单块路径。

先 `make emmc-model`，然后新建构建目录编译；运行中的 Loader 可用 `tools/hotload-ddr.py build/emmc-multi/bin/code472.bin --run` 更新。对 LBA 0 起 1024 扇区与已知镜像做 SHA256 对照，日志 cmd18 read ticks 为 CMD23 与单次 eMMC 读取的 24MHz 计数器差（不含 CMD13 与 USB）。如果传输异常，停止测试并断电恢复，不自动重试。尚未实机验证。

## 首次实机故障与修正

2026-12-02，e4d924b 在49.5MHz下第一次128扇区 CMD18：R1=0x900，Block Count=0，Auto CMD Error=1（未执行），IRQ=0x408000，DAT inhibit 仍置位；USB 按错误策略停止。改为手动 CMD23 预设块数，Transfer Mode=0x32，完全关闭 Auto CMD12/23；成功路径仍检查块数、IRQ、空闲和 CMD13。由于旧版本 USB 已停止，首次恢复必须冷启动；后续正常运行才可热更新。本修正尚待板卡验证。
