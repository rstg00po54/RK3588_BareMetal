# 自研 CODE472 eMMC 实机探测 V1

保留现有 DDR1848 CODE471 和 BootROM 返回逻辑。新增独立 CODE472，主体链接到 0x03001000，入口位置无关复制，DDR 栈 0x04001000。要求 EL3、MMU 和数据缓存关闭，入口状态不符时仅打印并停止。

本候选采用之前恢复的 IO、CRU 时钟、PHY 配置，结合标准 SDHCI 低速初始化。原厂 0xe7fc/e800 的中断状态使能配置、0xf320 的电源控制方式作为参考；不宣称完整等价。低速 375 kHz、1 bit、PIO，仅执行 CMD0/1/2/3/9/7/13/8；不发送 CMD6，不读写 eMMC 用户区，不擦除，不刷写，也没有 USB 服务。电压选择依据控制器能力，未核实板级电源控制或全部 CRU 门控状态，首次实机可能在 HOST RESET 或 CMD1 阶段失败。

## 编译与测试

```sh
git pull
make emmc-model
make ddr1848-emmc
```

板卡断电，重新进入 MaskROM；串口保持原 DDR 调试设置。
```sh
sudo rkdeveloptool db out/ddr1848-emmc/rk3588-emmc-probe-RAM-ONLY.bin
```

只允许 db，不允许 ul/wl/ef。因为 CODE472 不提供 USB Loader，db 返回后设备不一定继续出现在 rkdeveloptool ld 中；以 UART 为准。不要将镜像写入 Flash。

预计日志：RETURN TO BOOTROM → SELF CODE472 EMMC PROBE V1 RAM ONLY → IO PASS → HOST RESET PASS → HOST CLOCK PASS → CARD IDENTIFY START → CARD STAGE 9 → EMMC IDENTIFY PASS。

以前原厂 RFI 实测 61472768 个扇区，十六进制 0x3aa0000（以实际读取为准）。失败时提交从 SELF CODE472 开始的所有日志，尤其 FAIL RC、CARD STAGE、PRESENT、IRQ、CLOCK、COMMAND。阶段编号定义见 rk3588_mmc_card.h。

此版本尚未编译、上板验证；高频 HS200、DMA、普通扇区读取、USB 命令均未接入。
