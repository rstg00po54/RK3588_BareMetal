# RK3588 USBPlug v1.11 静态逆向笔记

## 固件基线

- 文件：`reference/rkbin/bin/rk35/rk3588_usbplug_v1.11.bin`
- Git blob：`ee5f227208788f334c11905824d8d44ed92c8b72`，90268 字节（0x1609c）。
- 原厂版本字符串：Boot1 Release Time: Oct 17 2023 17:09:54, version: 1.11（实机日志）。
- 本文全部函数名均为分析者命名，非原厂符号。没有执行固件，没有验证存储写入。

## 启动和重定位

文件偏移 0x0 的 AArch64 B 指令跳到 0x208；0x8 处为 RSAK 标记，末尾 0x16098 为 0x4b415351。入口读取并检查末尾标记，读取 MPIDR_EL1，包含 SRAM 邮箱和多核协调代码（0xff000004、0xff000008、0xff00001c）。0x2d4..0x2e0 传递复制参数：源 0x800、目的 0x03001000、目的结束 0x03016898；0x2fc 为逐字复制函数。0x2f8 跳到 0x030059fc，对应文件偏移 0x51fc。主体的地址转换：运行时地址 = 文件偏移 + 0x03000800（仅适用于复制后的主体，不适用于最初 SRAM/低地址入口）。VBAR_EL3 设置为 0x03013000。

0x51fc 主入口的直接调用顺序：
```text
0x51fc
  0x54f4
  0xf820
  0x5474  版本打印
  0x3328  芯片 ID 检查相关
  0x54f4
  0x9458
  0x82a8  RET 空桩（不是实际设置时钟函数）
  0x8258  RET 空桩
  0x4d78
  0x87e4  设备/存储相关候选
  0xc850
  0x8b2c  条件调用，打印 UsbBoot
  0x8ba0  USB 主循环候选，打印 powerOn
```

## 存储驱动分发表

0x69a8、0x69d4、0x69f8、0x6a20 等通过文件偏移 0x14e50 的指针表按设备索引间接调用。该表的前三项分别为 0x030154c8、0、0x03015628，对应索引 0、1、2。索引 2 的函数表位于文件偏移 0x14e28：

| 表内偏移 | 运行时指针 | 文件偏移 | 推断用途 |
|---|---|---|---|
| +0x00 | 0x0300fe2c | 0xf62c | SDHCI 对象初始化；设置控制器基地址 0xfe2e0000 |
| +0x08 | 0x0300ffc4 | 0xf7c4 | 状态判断 |
| +0x10 | 0x0300ffd8 | 0xf7d8 | 读块封装，直接调用 0xb0d8 |
| +0x18 | 0x0300fffc | 0xf7fc | 写块封装，直接调用 0xb284 |
| +0x20 | 0x0300fed0 | 0xf6d0 | 设备控制/信息查询分支 |

0x7fd0 为存储初始化调度，调用 0xf55c（IO 配置）、0x69d4（通过表 +0x00 调用）、0x69a8（通过表 +0x20 调用），有失败重试路径。0x7d28 调用 0x7fd0，随后读取并打印 BootCapSize、UserCapSize、FwPartOffset。0xf62c 在 0xf63c 调用 0xf55c，随后建立 SDHCI 对象；0xf4d0 与 0xf530 直接调用 0xd34c 卡初始化。完整回调链仍待核实。

| 文件偏移 | 识别结果及证据 |
|---|---|
| 0xf55c | eMMC IO，0xf574 引用 Emmc IO init. |
| 0x82ac | 实际 eMMC 时钟设置，0x834c 引用 SetEmmcClk，0x8374 写 0xfd7c0434；0x82a8 为独立 RET |
| 0x3370 | PHY 时钟，0x33d8 引用 Enable PHY CLK |
| 0xe504 | SDHCI 能力/版本，0xe554 引用 host->version |
| 0xe820 | SDHCI 复位相关，0xe890 引用 Reset never completed |
| 0xe89c | SDHCI 命令与 DMA，0xea90 引用 sdhci_setup_adma，0xedc4 引用 sdhci_complete_adma |
| 0xefd4 | SDHCI 时钟，0xf020 引用 sdhci_set_clock |
| 0xf3b0 附近 | SDHCI 时序及相邻初始化函数；边界待细分 |
| 0xe3d4 | SDHCI 响应提取；0xe454 才是 tuning 入口，0xe4bc 引用 sdhci_send_tuning |
| 0xd34c | MMC 卡初始化，含电压选择、容量、总线宽度日志 |
| 0xdd70 | MMC switch，0xddd4 引用 mmc_switch index |
| 0xd284 | 卡就绪等待，0xd320 引用 Timeout waiting card ready |
| 0xcec0 | MMC 命令/响应处理，存在多种 MMC_RSP 日志 |
| 0xb0d8 | MMC 读块，0xb1c4 引用 mmc_read fail |
| 0xb284 | MMC 写块，0xb378 引用 mmc write failed |
| 0x599c 附近 | 另一套 SDMMC 请求处理候选，SDC_BusRequest 与 hw_SDController.c 日志 |

## DWC3 与 USB 命令

| 文件偏移 | 证据 |
|---|---|
| 0x8b2c | 0x8b8c 引用 UsbBoot 日志；调用 0x9458，尾调用 0xc578 |
| 0x8ba0 | 0x8c10 引用 powerOn，0x8c48 调用事件处理，包含多个命令分支 |
| 0xabe8 | TRB 分配及 STARTTRANSFER 日志 |
| 0xb420 | TRB 完成、实际长度与请求长度日志 |
| 0xbea8 | 端点事件、FIFO、命令完成、stream 等日志 |
| 0xc328 | 端点相关日志 |
| 0xdee4 | 多个格式字符串的共同直接调用目标，格式化打印候选 |

主循环比较值 0x26（0x8c50）与 0x27（0x8cdc）分别对应包含 write vendor / read vendor 日志的分支；这里的 vendor 指存储中的 vendor 数据，不是 eMMC 普通块读写。另观察到 0x25、0x04、0x14、0x15、0x19 等比较值，不能在没有继续核对协议和上下文的情况下直接认定为 RockUSB 命令号。

## 后续实现路线

1. 自研 CODE472 最小入口及 DDR 执行，验证串口和交接，不初始化 Flash。
2. 复用已有 DWC3 USB Monitor 的硬件驱动，先验证 USB 枚举和只读握手。
3. 针对板卡 eMMC 实现 SDHCI IO、时钟、复位、命令和只读容量/EXT_CSD 查询。
4. 通过原厂只读 RCI/RFI/RCB 对照 USB 命令及返回格式，再添加普通块读取。
5. 后续另行设计安全的写入和回读验证，不在当前阶段操作真实存储。

本轮只增加静态逆向资料，不更改 DDR 或正式构建。函数边界、间接回调、USB 命令及寄存器序列尚未全部恢复；不等同于已可运行的 USBPlug 驱动。
