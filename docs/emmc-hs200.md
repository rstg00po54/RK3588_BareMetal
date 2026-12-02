# HS200 只读试验

新增 EMMC_HS200=ON，要求已验证的 EMMC_SPEED_TEST=2、EMMC_MULTI_READ=ON、EMMC_ADMA2=ON、EMMC_ADMA_FAST=ON。仅用于已确认 eMMC IO 固定1.8V 的板卡；LubanCat4 公开设备树使用 8bit HS400 1.8V（HS200 为其前置阶段），不代表任意板卡电压均适用。不会修改 PMIC 或板级电压。卡端 CARD_TYPE bit4、host SDR104、8bit、已验证 GPLL 必须满足。仅 CMD6 HS_TIMING=2，无持久分区修改。GPLL /3 为198/200MHz，不修改 PLL。禁卡时钟，配置 DLL，等锁定；host SDR104 + 1.8V 标志，CMD21 自动调谐最多40次，每次等待128字节硬件调谐完成。EXEC_TUNING 清零且 TUNED_CLK 置位才算通过；低速参考比对、EXT_CSD 和多块 DMA 自检后开放 USB 读取。失败不忽略、不自动降级；尝试复位 CMD/DAT，关闭卡时钟，保留 USB 热载（恢复建议冷启动）。没有写入/擦除、周期性重调谐或 HS400 支持。当前未实机验证。

参考：U-Boot drivers/mmc/rockchip_sdhci.c、Linux drivers/mmc/host/sdhci.c 及 sdhci-of-dwcmshc.c、Linux arch/arm64/boot/dts/rockchip/rk3588s-lubancat-4.dts。独立构建目录 build/emmc-hs200。失败后不要使用存储，断电重新加载 build/emmc-fast。成功后核对 512KiB 及32MiB SHA256，再做压力测试。

## 实机结果

5b4ba09：198MHz，DLL status=0x1012c，CMD21 32轮成功，HOST_CONTROL2=0x8b，HS_TIMING=2；2/4/5/8/128块逐字节比对通过。32MiB 1.380s，SHA256 与49.5MHz参考一致，约23.19MiB/s。保留此只读构建。后续见 [写入测试](emmc-write-test.md)。
