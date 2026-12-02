# RockUSB 标准写入实验

基线 c73d9c7 的 CMD24/CMD25 真实写入通过。新增可选 EMMC_WL_SECTORS（默认0禁用），与 EMMC_WRITE_TEST_LBA 共同指定窗口，单次1–128块。协议参考 rockchip-linux/rkdeveloptool 的 RKComm.h / RKComm.cpp，WRITE_LBA=0x15、OUT、CDB10、subcode0、LBA/count大端。USB OUT TRB 直接写入 0x02130000，完成且长度、哨兵、CPU 状态通过后 eMMC ADMA2 读该缓冲，CMD24 或 CMD23+CMD25。检查卡用户区、写保护、HS200、cache禁用、CMD13及逐扇区CMD17读回。完整校验才返回成功CSW，失败不自动重试。读写请求串行，保留私有四块测试。无擦除和任意窗口外写入。越界请求终止 USB，不接收数据。

首次测试建议显式窗口 LBA65536、2048块（1MiB，非已知空闲区域，操作者确认后才写）。先用 rl 备份且保留原文件，创建不同测试数据，wl 写入、rl 核对、wl 恢复、rl 核对。错误后冷启动，保留原备份。禁止重要数据盘、禁止掉电；不要把测试通过理解为全盘可靠。默认构建仍为只读。当前未编译或实机验证。参考 https://github.com/rockchip-linux/rkdeveloptool/blob/master/RKComm.cpp 。

## 实机验证

08c2cbd：标准 wl 写入 1MiB 随机数据 1.341s，主机读回 SHA256 一致，原始 1MiB 恢复后 SHA256 一致。默认简洁日志及诊断命令见 [Loader 日志](loader-log.md)。
