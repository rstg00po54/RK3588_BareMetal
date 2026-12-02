# eMMC ADMA2 只读试验

基线 4757069，49.5MHz HS SDR 保持不变，启用 EMMC_SPEED_TEST=2、EMMC_MULTI_READ=ON、EMMC_ADMA2=ON。单块仍为 CMD17 PIO；2–128 块使用手动 CMD23 + CMD18 ADMA2，legacy 32-bit 描述符，关闭 Auto CMD，不使用零长度编码。两段最多各32KiB。依据 Linux SDHCI 寄存器定义（https://github.com/torvalds/linux/blob/master/drivers/mmc/host/sdhci.h）。

独占 DDR 表 0x02120000（16字节）与数据 0x02130000（64KiB），各64字节前后哨兵，未请求尾部填充验证；EL3 MMU/Dcache 必须关闭，屏障后启动 DMA，完成后 CPU 复制至 USB 读缓冲。未验证 eMMC AXI master 对该 DDR 区域的访问权限；禁止为通过试验开放整个 DDR firewall。失败时检查 ADMA/IRQ 状态，复位 CMD/DAT，不能证明停止则停止运行要求断电。若安全停止则启动 USB 热载，禁用存储服务。无写入/擦除。自检 2、4、5、8、128 块并与 CMD17 比较。现为候选，未上板。

make emmc-model 后编译：cmake -S . -B build/emmc-adma -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON；cmake --build build/emmc-adma -j。热载 CODE472 后检查串口，再执行 rl 0 1024 并核对 SHA256。adma read ticks 只计入 CMD23/CMD18 DMA 硬件流程，不含缓冲初始化、复制、CMD13 或 USB。

## 实机验证

e790d68：在线更新正常，2/4/5/8/128 块自检均与 CMD17 一致，1024 扇区 SHA256 与原基线匹配。典型 128 块 DMA 为 0x94c0 ticks / 24MHz = 1.587ms，约 39.4MiB/s；主机端 0.362s / 512KiB，约 1.38MiB/s。首次主机请求 0xa01f1 ticks 约 27.3ms，尚不确定原因。

## 共享 DMA 缓冲与计时

新增可选 `-DEMMC_ADMA_FAST=ON`（要求 ADMA2）。eMMC 与 USB 串行复用已验证的 0x02130000 / 64KiB；普通 128 块请求取消 CPU 填充和二次复制，保留 DMA 描述符和缓冲哨兵，部分请求仍初始化并验证未请求尾部。自检使用同一缓冲，启动时 USB 尚未运行；运行时 CSW 完成才接收下一个 CBW。单块 CMD17 继续使用原 512B USB IN 缓冲。读成功不逐请求打印，错误日志保留。串口 Shell 空闲时执行 perf clear，PC 读取完成后执行 perf；所有数值为十六进制，计时单位 24MHz tick。DMA 为 CMD23/CMD18 之和，storage 含 DMA、哨兵、CMD13、准备和其他处理，usb in 包含提交 IN TRB 至其完成事件，csw 为提交 CSW 至完成，total 为单笔读服务时间总和；span 为第一笔开始至最后一笔完成，包含请求间空闲。未改变 USB 协议或 Flash 内容。尚未实机验证。

## 共享 DMA 实机验证

95815ba：512KiB 70ms，SHA256 与低速参考一致；两次32MiB分别1.950s与1.965s，SHA256相同（71f6985fdc281515473afffa3dd113ece8345c5bd4b941edd331235f33fa5fe0），平均约16.35MiB/s。保留该构建作为回退基线。下一步见 [HS200](emmc-hs200.md)。
