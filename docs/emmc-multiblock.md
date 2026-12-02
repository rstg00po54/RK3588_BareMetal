# eMMC CMD18 分段 PIO 读取

`-DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON`：在已验证 HS SDR 上增加 CMD23 + CMD18。RockUSB 请求仍为 1–128 块；底层 PIO 单次最多 4 块，单块及尾部使用 CMD17。每段完成检查 IRQ、块计数、总线空闲及 CMD13 TRAN，全部通过才交给 USB，异常不重试、不返回部分数据。仅用户区读取，无写入。

## 实机诊断

- e4d924b：128 块 PIO 失败，IRQ 0x408000，Auto CMD Error=1。
- b0c823a：手动 CMD23 后 Auto CMD Error=0，IRQ 仍为 0x408000；bit22 是 Data End Bit Error，不是 Auto CMD Error。
- fc9dad1：24MHz 下 2 块逐字节比较通过；8 块仅 CPU 搬运 3 块后出现 Data End Bit Error。USB 枚举和热载服务保留。
- U-Boot 已记录 RK3568/RK3588 在低于 HS200 的 PIO 模式下单次 CMD18 超过 4 块会引发此错误。参考 https://qemu.googlesource.com/u-boot/+/refs/tags/v2025.01-rc4/drivers/mmc/rockchip_sdhci.c 与 https://lists.u-boot-project.org/pipermail/u-boot/2023-April/515865.html 。

本版采用已知的 4 块限制，不屏蔽数据错误。启动分别在 24MHz 与 HS SDR 检查 2、4、5、8、128 块分段请求，并与 CMD17 逐字节比较。串口 cmd18 segmented read ticks 包含 CMD23、CMD18、CMD13 及分段开销，不含 USB。

## 验证

先 make emmc-model，再编译并通过 tools/hotload-ddr.py 更新 CODE472。正常启动后读取 LBA 0–1023 并与参考镜像比较 SHA256。若新版本不能恢复卡状态则断电冷启动。当前修改尚未实机验证；后续使用 DMA 或 HS200 突破单次 4 块限制。

## V4 实机结果

4757069 四块分段 PIO 在线更新通过，1024 扇区 SHA256 匹配，耗时 0.362s。下一阶段 [ADMA2](emmc-adma2.md)。
