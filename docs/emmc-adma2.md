# eMMC ADMA2 只读试验

基线 4757069，49.5MHz HS SDR 保持不变，启用 EMMC_SPEED_TEST=2、EMMC_MULTI_READ=ON、EMMC_ADMA2=ON。单块仍为 CMD17 PIO；2–128 块使用手动 CMD23 + CMD18 ADMA2，legacy 32-bit 描述符，关闭 Auto CMD，不使用零长度编码。两段最多各32KiB。依据 Linux SDHCI 寄存器定义（https://github.com/torvalds/linux/blob/master/drivers/mmc/host/sdhci.h）。

独占 DDR 表 0x02120000（16字节）与数据 0x02130000（64KiB），各64字节前后哨兵，未请求尾部填充验证；EL3 MMU/Dcache 必须关闭，屏障后启动 DMA，完成后 CPU 复制至 USB 读缓冲。未验证 eMMC AXI master 对该 DDR 区域的访问权限；禁止为通过试验开放整个 DDR firewall。失败时检查 ADMA/IRQ 状态，复位 CMD/DAT，不能证明停止则停止运行要求断电。若安全停止则启动 USB 热载，禁用存储服务。无写入/擦除。自检 2、4、5、8、128 块并与 CMD17 比较。现为候选，未上板。

make emmc-model 后编译：cmake -S . -B build/emmc-adma -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON；cmake --build build/emmc-adma -j。热载 CODE472 后检查串口，再执行 rl 0 1024 并核对 SHA256。adma read ticks 只计入 CMD23/CMD18 DMA 硬件流程，不含缓冲初始化、复制、CMD13 或 USB。
