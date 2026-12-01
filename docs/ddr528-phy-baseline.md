# 528 MHz PHY 基线，v0.8

板卡报告 OpenBoot v0.8 C ENTRY OK、BSS zero PASS、EL3、MMU 与 Cache 关闭。四个 ddrphy 命令全部完成，每通道 24 次读。

| 偏移 | CH0 | CH1 | CH2 | CH3 |
|---|---|---|---|---|
| 0xB0 | 2002EF7F | 2002EF7F | 2002EF7F | 2002EF7F |
| 0xB4 | 5DFC0202 | 5DFC01FE | 5DFC01FE | 5DFC01F9 |
| 0xB8 | 00000210 | 00000210 | 00000210 | 00000210 |
| 0x580 | 0 | 0 | 0 | 0 |
| 0x190+12*i (i=0..7) | 0 | 0 | 0 | 0 |
| 0x614+12*i (i=0..7) | 0 | 0 | 0 | 0 |
| 0x18C, 0x610 | 0 | 0 | 0 | 0 |
| 0xDC0, 0xDC4 | 0 | 0 | 0 | 0 |

84 次零读取、12 次非零读取。B0/B4/B8/580 与 v0.7 相同。不假定零表示未训练。print_train_result 函数具有模式相关分支及独立读/写报告。四字节读取不是完整 PHY 配置或重放方案。

## 下一对照实验

使用完全相同 v0.8 载荷配未修改原厂 DDR：
```sh
make -f boot/v08.mk pack
sudo rkdeveloptool db out/v08/rk3588-baremetal-ram-only.bin
```
实验之间冷复位进入 MaskROM。检查原厂频率和 Shell 标记，再运行 ddrphy0..3。与该快照比较。无 Flash 写入。
若高频仍为零，优先追踪实际初始化写路径和寄存器模式选择，而非扩展快照。宣称稳定前仍需有界 DDR 内存测试。
