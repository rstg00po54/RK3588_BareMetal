# eMMC 四扇区写入实验

默认固件完全不启用写入。明确指定 `-DEMMC_WRITE_TEST_LBA=65536`（示例，必须由操作者确认可临时覆盖该位置；LBA>=65536 并不保证空闲）且启用 HS200/ADMA2/零拷贝才编译实验接口。窗口严格固定四扇区，私有 d9/da/db；CMD24 单扇区、CMD23+CMD25 四扇区、DMA 写方向、等待完成及 CMD13 TRAN、CMD17 逐字节校验。检查用户区、CSD 写保护、EXT_CSD cache 禁用、哨兵、CRC32、容量和卡状态。不会在启动时写入、不支持 wl/擦除、分区切换、任意 LBA 写入。

`sudo python3 tools/emmc-write-test.py --lba 65536 --backup write-backup.bin --yes` 会先读取四扇区、保存并 fsync 原始备份和 CID/LBA/SHA256 元数据、复核后写入不同的数据、验证 CMD24/CMD25，再恢复原四扇区并验证。不要使用装有重要数据的设备；掉电或驱动故障可能造成损坏，备份不等于保证恢复。失败不自动重试，保留备份，冷启动后用同一实验固件及 `--restore --yes` 恢复。原厂工具亦可在确认设备、LBA 后用于恢复。当前仅候选，未编译和上板。

## 实机结果

c73d9c7：LBA65536，CMD24 单块、CMD25 四块、主机和板端读回比较、恢复原始四块全部通过。后续标准写入见 [RockUSB wl](emmc-rockusb-write.md)。
