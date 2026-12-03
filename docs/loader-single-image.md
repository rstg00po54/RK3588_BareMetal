# MaskROM 单镜像启动

## 目标与边界

当前 eMMC 自主启动、读写擦除、同版本自更新读回均已实测。新增独立 MaskROM 下载产物 `loader.bin`，在 CODE471 后内嵌与 eMMC 使用同格式的 RLB1，避免第二次 EP0 上传。两段仍独立链接，不在本次重构 DDR 或 Loader 内部。普通 code471.bin、code472.bin、idbloader.img、loader-payload.bin 的构建和用途不变。

| 地址 | 内容 |
|---|---|
| ff001000..ff020fff | CODE471、128KiB 探针 |
| ff021000 起 | 内嵌 RLB1，最多 129 扇区 |
| ff081000..ff0c0fff | CODE471 工作区、向量、栈 |
| 05000000..0500ffff | DDR 中转（CRC32 和两侧哨兵） |
| ff0c1000..ff0d6fff | CODE472 最终执行、BSS |
| ff0d7000..ff0dcfff | CODE472 栈 |

单镜像最大 197120 字节（128KiB+512+64KiB）；链接器限制第一段不得覆盖内嵌 RLB1，后者不得覆盖状态区。BootROM 此前只实测过128KiB大镜像，超过该值仍需验证，不能只凭物理 SRAM 容量宣称支持。CODE472 先验证 SRAM 内嵌 CRC，再停止 BootROM DWC3 DMA，复制到 DDR 并校验 CRC 和哨兵，由原 PIC 入口重定位 IRAM。单镜像明确不读取 eMMC RLB1、不回退中间 EP0；失败断电使用旧双文件救援。启动本身不写 eMMC 用户区，之后常驻 Loader 具备其编译配置定义的能力。

## 构建

使用独立目录，保留原已验证 build/flash、build/iram-update。

```sh
git pull --ff-only
cmake -S . -B build/single \
  -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON \
  -DLOADER_IRAM=ON -DLOADER_USB_MST23=ON -DLOADER_USB_DMA_DDR=ON \
  -DLOADER_SINGLE_IMAGE=ON -DLOADER_COLD_RW_TEST=ON -DLOADER_SELF_UPDATE=ON \
  -DLOADER_DISPLAY=OFF -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON \
  -DEMMC_ADMA2=ON -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON \
  -DEMMC_WRITE_TEST_LBA=65536 -DEMMC_WL_SECTORS=1024 -DEMMC_ERASE_TEST_LBA=65536 \
  -DEMMC_WL_FAST_VERIFY=ON -DEMMC_WL_TUNED_VERIFY=ON -DEMMC_WL_CACHE_VERIFY=OFF
cmake --build build/single -j
cmake --build build/rkboot -j
ls -l build/single/bin/{loader,code471,code472}.bin
```

## RAM 实机验证

断电进入 MaskROM，只连接一台目标设备：

```sh
sudo build/rkboot/rkboot boot build/single/bin/loader.bin
sudo build/rkboot/rkboot ls
sudo build/rkboot/rkboot info
```

预期 UART：DDR 训练、REFERENCE POLICY PASS，然后 [singleboot] embedded RLB1 check、SRAM CODE472 CRC32 PASS、DDR staging CRC32 PASS; direct jump、IRAM Resident、MST23 policy PASS、RockUSB ready。主机应只有一次 BootROM 下载和最终自研 Loader 枚举，不出现 1209:0447 的 EP0 中间上传阶段。不出现 singleboot 标记则不能证明单镜像路径生效。然后执行 usb probe 和只读回归。无需烧录 eMMC；关电后正常启动仍是原 eMMC 独立 Loader。禁止把 loader.bin 写入 LBA64 或 LBA2048；两者仍只接受相应 IDB / RLB1。

## 失败恢复

如果 BootROM 拒收大镜像、远端 CRC 错误或 USB 未枚举，记录完整 UART 及主机输出，不自动重发。断电重新进入 MaskROM，使用已知正常旧双文件命令。未交叉编译和未实机验证本新增路径。

## 主机无输出卡住的排查

发送镜像提示原先在 libusb_init、文件校验、USB 扫描与打开后才输出；无发送提示不能推断大镜像已经下载。新增主机阶段日志（stderr），不修改固件与 USB 协议。先结束之前被 Ctrl-Z 暂停的 boot 进程（确认不是其他写擦任务），断电进入 MaskROM，检查 VMware USB 连接是否交给 Ubuntu，使用 lsusb 和 rkboot ls 确认。若 lsusb 自身卡住，先检查宿主机 USB 转发和 Linux 进程 D 状态；timeout 也不能保证中断不可中断内核调用。重新编译上位机后再次单镜像下载，按最后一条阶段日志定位。发送进度按16KiB打印，错误报告 offset/len/rc；仍保留末包状态未确认后只等待枚举、不自动重发的行为。尚未实机验证该诊断版本。

## 实机下载及枚举通过（2026-12-03，c4acd7b / ed6e6fe）

编译通过，loader.bin=186880 bytes（182.5KiB），CRC16=27e9。主机 MaskROM 003:047 发送完整镜像（含 CRC16 共186882 bytes），最后一包状态未确认后不重发，直接识别 003:048 自研 Loader，未执行中间 EP0 上传。用户提供的串口后半段显示 HS200 198MHz、ADMA2、MST23 原值及回读均为 ffff0000、USB 480Mbps / RockUSB ready、测试区写擦配置正常。由此确认大于128KiB的 MaskROM 单镜像下载及最终枚举通过；用户未附前半段 singleboot 两次 CRC32 日志，仍建议保留完整启动记录并进行 info/read/usb probe 回归。不修改 eMMC，也不宣称所有 SRAM 地址或512KiB下载上限均已验证。
