# USBPlug v1.11：eMMC SoC 级寄存器恢复

基线为 Git blob ee5f227208788f334c11905824d8d44ed92c8b72。以下偏移为原厂固件文件偏移。功能名称为分析者命名。

## IO（0xf55c，设备 2）

0xf594/0xf598/0xf59c 分别写 0xfd5f8040、0xfd5f8058、0xfd5f805c，值均为 0xffff1111。0xf5a0..0xf5a8 读改写 0xfe0300a8，仅保留低 16 位。

## 时钟（0x82ac）

0x82a8 是 RET 空桩，真正的时钟入口从 0x82ac 开始。解码无符号比较阈值 199999999、149999999、99999999、49999999、23999999；0x835c..0x8374 使用 ADD LSL #8 和 ORR LSL #14 计算 0xfd7c0434 写值：

| 输入 Hz | source | divider | 写值 |
|---:|---:|---:|---|
| 375000 | 2 | 64 | 0xff00bf00 |
| 24000000 | 2 | 1 | 0xff008000 |
| 50000000 | 0 | 12 | 0xff000b00 |
| 100000000 | 0 | 6 | 0xff000500 |
| 150000000 | 1 | 5 | 0xff004400 |
| 200000000 | 0 | 3 | 0xff000200 |

零频率直接返回，不写寄存器。这里的 source/divider 来自指令和日志，不宣称已经独立测量实际时钟。

## PHY（0x3370）

寄存器基址 0xfe2e052c；低频和高频以 100 MHz 分界。低频关闭 DLL 相关配置，高频通过 0xfe2e0800 启动 DLL，轮询 0xfe2e0840 的 0x300 掩码直到 0x100。timing 10 走单独配置分支，实机此前日志是 timing 9。C 版本保留寄存器序列，将无界轮询改为有界轮询。

## SDHCI 下一阶段

- 0xe820：向控制器 +0x2f 写 8 位 reset mask，轮询该 mask 清零。
- 0xe504：读取 +0xfe（16 位版本）、+0x40/+0x44（32 位 capabilities）。
- 0xefd4：清零 +0x2c（16 位时钟控制），调用时钟回调，计算 SDHCI 分频，等待稳定，调用 PHY 后使能卡时钟。
- 0xf3b0：读改写 +0x3e（16 位 Host Control 2）；相邻的 0xf478 是另一函数。
- 0xe89c：等待 +0x24 的 inhibit 位，清 +0x30 中断状态，配置数据超时、块长度、块数，再走命令/DMA 处理。完整参数及错误路径仍待恢复。

## 新增源码与验证

drivers/storage/emmc/rk3588_emmc.c 和 .h 提供基于回调的 IO、时钟和 PHY 实现，不接入正式 DDR 或 CODE472，不访问真实硬件，不发送 MMC 命令，不读写存储数据。仅为待验证的驱动组件。

主机测试：

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror -Idrivers/storage/emmc \
    drivers/storage/emmc/rk3588_emmc.c drivers/storage/emmc/test_emmc_model.c \
    -o /tmp/rk3588-emmc-model
/tmp/rk3588-emmc-model
```

测试使用模拟寄存器；即使通过也不等同于板卡验证。后续先完成 SDHCI 复位、命令和只读识别，再考虑普通块读取。
