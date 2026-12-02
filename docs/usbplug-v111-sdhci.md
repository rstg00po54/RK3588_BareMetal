# USBPlug v1.11：SDHCI 命令与响应恢复

基线 Git blob ee5f227208788f334c11905824d8d44ed92c8b72。

- 0xe820：8 位 reset +0x2f，轮询复位掩码清零。
- 0xe504：读取 +0xfe、+0x40、+0x44。
- 0xe89c：从命令对象 +0 读取 16 位命令号，+4 读取 32 位响应标志，+8 读取参数；+0x24 检查 inhibit，+0x30 写全 1 清中断。0xeb60..0xeb70 写参数 +8、命令 +0xe。0xeb9c..0xebd8 检查中断与响应。
- 0xe3d4..0xe430：响应提取，R2 从控制器 +0x1c 向低地址读取 32 位字，左移 8 位并拼接前一个字节；非 R2 读取 +0x10。纠正早先将 0xe3d4 标记为 tuning 的误判；tuning 入口为 0xe454。
- 0xcec0：通过设备对象 +0x50 的回调发送命令，随后打印响应。0xd284 使用 CMD13 查询 ready for data，原厂等待约 10000 次，每次延时 100 us，错误掩码 0xfdf94080。
- 0xe89c 后半存在 PIO（+0x20 数据端口）及 ADMA 路径；尚未完整恢复，不在当前实现范围。

新增 rk3588_sdhci.c/.h：仅开放 CMD0/1/2/3/7/9/13，无数据命令；保留原厂访问宽度与响应读取方式。命令标志、R1b 忙等待采用标准 SDHCI 简化方案，超时由调用者指定，不宣称与原厂逐指令等价。不启用自动重试，不发送 CMD6、块读写或擦除。尚未接入硬件或 CODE472。

模型测试：
```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Idrivers/storage/emmc \
    drivers/storage/emmc/rk3588_sdhci.c drivers/storage/emmc/test_sdhci_model.c \
    -o /tmp/rk3588-sdhci-model
/tmp/rk3588-sdhci-model
```

另修正 0x8340 的 CSINC 指令解码：24MHz 至不足 50MHz 的 divider 为 1，CRU 写值 0xff008000。原 375kHz 与 200MHz 分支不变。

## CMD8 与卡识别（追加）

0xd34c 主初始化内 0xd418..0xd42c 构造 CMD0，0xd4a4/0xd4e0/0xd51c 调用 0xd200（CMD1 相关），0xd56c..0xd580 构造 CMD2，0xd5c8..0xd5d8 构造 CMD3，0xd668..0xd678 构造 CMD9。0xd0b4 构造 CMD8 和 512 字节数据请求，0xd988 和 0xda68 调用该函数；0xec48 的读数据指令访问 SDHCI +0x20。0xd990 读 EXT_CSD[192]。

新增 rk3588_sdhci_ext_csd 采用标准 SDHCI PIO 单块读取（不启用 ADMA），rk3588_mmc_identify 按 eMMC 卡识别顺序调度。EXT_CSD 解析 192/196/212..215/226；只支持扇区寻址高容量卡。与原厂不同：固定 OCR 请求、RCA=1，保留 1 bit 低速模式，不发 CMD6、不改 EXT_CSD、不读写用户区。调用者须先配置控制器时钟、电源和中断状态使能；当前未接入启动入口。返回失败不得继续使用卡。

模型测试：
```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Idrivers/storage/emmc \
    drivers/storage/emmc/rk3588_sdhci.c drivers/storage/emmc/rk3588_mmc_card.c \
    drivers/storage/emmc/test_mmc_card_model.c -o /tmp/rk3588-card-model
/tmp/rk3588-card-model
```
