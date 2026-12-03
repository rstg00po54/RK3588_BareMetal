# DDR 热加载 V9

V8 已实机验证 GPT、128 扇区/命令和两次 1024 扇区一致性。V9 复用 SRAM 上传的顺序写入、CRC32、显式执行及停止 USB 后跳转机制，保留原有只读 Flash 功能。

## 首次启动

```sh
git pull --ff-only
sh tools/build-ddr1848-self-usbplug-emmc.sh
# 从 MaskROM 冷启动一次
sudo timeout -k 3s 30s rkdeveloptool db out/self-usbplug-emmc/rk3588-self-usbplug-emmc.bin
sudo rkdeveloptool ld
sudo rkdeveloptool td
sudo rkdeveloptool rfi
```

## 不断电重新编译、上传和执行

```sh
HOT_ONLY=1 sh tools/build-ddr1848-self-usbplug-emmc.sh
sudo python3 tools/hotload-ddr.py --status
sudo python3 tools/hotload-ddr.py out/self-usbplug-emmc/code472.bin --run
sudo rkdeveloptool ld
sudo rkdeveloptool td
```

需要 python3-usb。只传原始 code472.bin，不传 boot_merger 容器。省略 --run 仅上传校验，不执行。执行后正常 USB 短暂断开并重新枚举；若失败需冷启动。不要用 rkdeveloptool db 替代私有热加载命令。

## 地址及协议

| 区域 | 地址 |
|---|---|
| USB 事件与小型 DMA | 0x02002000 附近 |
| 64 KiB 连续读缓冲 | 0x02100000 |
| CODE472 主体 | 0x03001000 |
| CODE472 栈顶 | 0x04001000 |
| 热加载槽 | 0x05000000–0x0500ffff |

私有 RockUSB CBW CDB 长度 16，字段小端。d0 指定总长度/CRC32，d1 顺序上传 512B，d2 校验，d3 执行，d4 查询状态。固件拒绝超出 64 KiB、越界、乱序及 CRC 不符的上传。只在执行命令的 CSW 完成后停止并复位 USB，清除旧 DMA 地址，同步指令缓存，跳入原始 CODE472 的位置无关入口。新程序复制到原链接地址并初始化 BSS，自行启动 USB/eMMC；不再执行 CODE471 DDR 初始化。

CRC32 是传输完整性检查，不是签名或访问认证；仅供可信物理连接的开发调试。没有 Flash 写入、擦除或任意地址写入命令；加载的自有代码本身必须可信。V9 尚未实机验证，USB 热重枚举和 eMMC 重初始化是否稳定需测试。
