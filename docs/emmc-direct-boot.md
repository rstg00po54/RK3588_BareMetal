# 自研 eMMC 直接启动第一阶段

DDR_LARGE_SRAM=ON 已验证 128KiB MaskROM 传输。新增 DDR_EMMC_BOOT=ON，链接已实测 eMMC 低速驱动；DDR 完成后从 eMMC 用户区 LBA2048 读取 RLB1 头及 CODE472，校验头和 payload CRC32、入口、长度及 DDR guard，再停止旧 USB 并直接跳转 0x05000000。不返回 BootROM。缺失镜像或校验失败回到原 USB 接管路径。当前仍需先通过 MaskROM 发送 CODE471；没有修改 IDB，未实现上电自动加载 CODE471。真正 Flash 冷启动时 USB 时钟/复位状态仍需核对。无自动写入代码，先使用已验证写入 Loader 安装独立 payload。LBA2048..2176 会覆盖旧数据，仅用于当前无需保存 Android 的实验板；若写入窗口不包含该区，禁止扩大范围后盲写，先按已有配置构建安装 Loader。首次实验使用只读常驻 Loader。尚未编译/实机验证。

构建：

```sh
cmake -S . -B build/emmcboot -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON -DLOADER_DISPLAY=ON -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON
cmake --build build/emmcboot -j
cmake --build build/rkboot -j
```

先用既有 RAM-only 写入 Loader（显示关闭）确认 info、写入窗口，备份 LBA2048..2176，再执行：

```sh
sudo build/rkboot/rkboot read 2048 129 old-payload.bin
sudo build/rkboot/rkboot write 2048 build/emmcboot/bin/loader-payload.bin --yes
```

断电进入 MaskROM，使用新上位机：

```sh
sudo build/rkboot/rkboot boot build/emmcboot/bin/code471.bin build/emmcboot/bin/code472.bin
```

新版主机等待 EP0 或直接 Loader 枚举。必须从 UART 确认 [flashboot] CODE472 CRC32 PASS; direct jump，不能把 USB fallback 当作 Flash 读取成功。原 USB boot 仍正常可用。
