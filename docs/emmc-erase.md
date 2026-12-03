# eMMC 单组擦除实验

默认关闭。配置 EMMC_ERASE_TEST_LBA（十进制），低于65536必须额外 EMMC_ERASE_BOOT_AREA=ON。仅用户区，禁止切换 boot0/boot1；只允许从指定起点擦除一个实际 HC_ERASE_GRP_SIZE 组，不向外对齐扩张。若 ERASE_GROUP_DEF 未设置、组未知或超过 RockUSB 16-bit count，拒绝。CMD35/36 使用包含式范围，CMD38 arg=0 普通擦除，检查 R1、忙等待与最终 CMD13；不承诺物理安全清除。标准 RockUSB 0x25 无 payload，0xdc 私有查询提供 CID、精确范围；默认不支持整盘 ef。

先用默认构建读取启动日志的 Erase group；只有确认实际组、分区及备份后才启用擦除。备份工具 tools/emmc-erase-test.py --info；--lba <起点> --backup <新文件> 只读并保存两次一致的备份及 CID/hash；同参数加 --erase --yes 才发送一次擦除，要求实时数据与备份相同，失败不自动重试。擦后报告读回 SHA256、全0/全FF及是否变化。低 LBA 写入仍然禁用，自研恢复低 LBA 功能未实现，备份不能保证现有 Loader 可恢复启动区；如需擦除，应先准备原厂恢复途径。无实机验证。

## 擦除组初始化修复

97c2ff7 实机启动成功但 erase group=0，0xdc 查询错误结束 USB。现在查询即使不可擦除也返回完整32B（count=0），不会因无效窗口主动断开。启用擦除实验时读取并打印 EXT_CSD[175/224/223]；若支持高容量组且 bit0 未开启，通过唯一新增 CMD6 参数 0x03af0100 设置易失 ERASE_GROUP_DEF=1，CMD13 和 EXT_CSD 重新确认。此做法参考 Linux drivers/mmc/core/mmc.c 的 mmc 初始化；不执行 CMD35/36/38，不写用户区或 boot 分区。失败禁用存储，重启恢复原配置。待实机验证。

## 实机联合验证与完整用户区写入窗口

20120cd 实机：ERASE_GROUP_DEF 设置通过，1024 扇区（512 KiB）单组擦除成功；主机读回全零。连续三个组随机写入（1.5 MiB）读回 SHA256 一致；中间组擦除后两侧数据逐字节一致，设备端擦除 2 ms，主机 5 ms。此板用户区容量 61472768 扇区。

新增显式 `EMMC_WRITE_BOOT_AREA=ON` 才允许写窗口起点低于65536。完整用户区仍需指定 `EMMC_WRITE_TEST_LBA=0` 与实际卡容量 `EMMC_WL_SECTORS=61472768`，其他板卡须改为实际容量；每请求最多128扇区，既有卡容量检查、写后读回、用户区限制均保持。默认只读，不切换 boot0/boot1，不支持整盘 ef。低地址写入可能破坏启动镜像，仅用于无需保留数据且有 MaskROM 恢复途径的测试板。新增边界模型断言，尚未编译及实机验证。

## 完整用户区擦除实验

bef1957 实机：LBA0 与末尾 LBA61472640 各128扇区随机写入后逐字节读回一致。新增 `EMMC_ERASE_FULL_USER=ON`，同时要求 `EMMC_ERASE_BOOT_AREA=ON`、`EMMC_ERASE_TEST_LBA=0`。标准 ef 的上游 RKDevice.cpp 每请求32768扇区；完整模式仅接受不超过32768扇区且起点、长度均按实际擦除组对齐的范围，容量必须为整 MiB 且可整组覆盖。逐组执行已验证的 CMD35/36/38，错误即停止，不自动重试。新增 READ_FLASH_ID 0x01 返回协议类型 EMMC，供 GetFlashInfo 识别。0xdc 查询仍只提供首组信息。默认仍限制单组或关闭擦除。未编译、未实机验证；上游 ef 完成后还会等待 MaskROM 枚举，目前 Loader 不自动重启。仅限允许销毁全部用户区数据的板卡，不是物理安全清除，不触及 boot0/boot1/RPMB。

## 整盘擦除与热更新实测

79f7a52 实机：CODE472 热更新 CRC32 通过（原始45088B，补齐45568B）；rid 返回 EMMC、rfi 容量61472768扇区、td 成功。rkdeveloptool ef 返回 Erasing flash complete，主机总耗时73.601秒。没有全盘读回，尚需抽样确认擦除结果。保留 RAM Loader，后续以自研 rkboot 逐步替换主机工具。
