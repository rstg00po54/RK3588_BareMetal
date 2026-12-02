# eMMC 单组擦除实验

默认关闭。配置 EMMC_ERASE_TEST_LBA（十进制），低于65536必须额外 EMMC_ERASE_BOOT_AREA=ON。仅用户区，禁止切换 boot0/boot1；只允许从指定起点擦除一个实际 HC_ERASE_GRP_SIZE 组，不向外对齐扩张。若 ERASE_GROUP_DEF 未设置、组未知或超过 RockUSB 16-bit count，拒绝。CMD35/36 使用包含式范围，CMD38 arg=0 普通擦除，检查 R1、忙等待与最终 CMD13；不承诺物理安全清除。标准 RockUSB 0x25 无 payload，0xdc 私有查询提供 CID、精确范围；默认不支持整盘 ef。

先用默认构建读取启动日志的 Erase group；只有确认实际组、分区及备份后才启用擦除。备份工具 tools/emmc-erase-test.py --info；--lba <起点> --backup <新文件> 只读并保存两次一致的备份及 CID/hash；同参数加 --erase --yes 才发送一次擦除，要求实时数据与备份相同，失败不自动重试。擦后报告读回 SHA256、全0/全FF及是否变化。低 LBA 写入仍然禁用，自研恢复低 LBA 功能未实现，备份不能保证现有 Loader 可恢复启动区；如需擦除，应先准备原厂恢复途径。无实机验证。

## 擦除组初始化修复

97c2ff7 实机启动成功但 erase group=0，0xdc 查询错误结束 USB。现在查询即使不可擦除也返回完整32B（count=0），不会因无效窗口主动断开。启用擦除实验时读取并打印 EXT_CSD[175/224/223]；若支持高容量组且 bit0 未开启，通过唯一新增 CMD6 参数 0x03af0100 设置易失 ERASE_GROUP_DEF=1，CMD13 和 EXT_CSD 重新确认。此做法参考 Linux drivers/mmc/core/mmc.c 的 mmc 初始化；不执行 CMD35/36/38，不写用户区或 boot 分区。失败禁用存储，重启恢复原配置。待实机验证。
