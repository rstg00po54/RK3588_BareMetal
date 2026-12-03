# CODE472 固件自更新（实验）

## 已验证与未验证

冷启动写擦实机已通过，见 [写擦验证](emmc-cold-rw.md)。新增独立开关 LOADER_SELF_UPDATE=ON，默认不启用；仅允许已验证 cold RW 配置。普通 WRITE_LBA / ERASE_LBA 的测试区限制不变。同版本自更新已编译并实机通过上传、正文/头写入及独立读回；后续 ls/info 正常。异版本及断电容错仍需验证。

## 协议和范围

- D7 状态快照偏移100：UPD1 (0x31445055) 能力标记。
- 复用 D0/D1/D2/D4：原始 CODE472 按512字节补零，最多64KiB，顺序上传 DDR 0x05000000，CRC32 完整性检查。
- DF：16字节 CDB，OUT 无数据；CDB+1 UPD1，+5 padded size，+9 CRC32（LE）；仅 verified staging 可提交，提交后状态消耗。拒绝显示已运行、存储未就绪等状态。
- 只写固定 LBA2049..2176 中镜像实际占用的扇区，正文写入与读回成功后再写 LBA2048 RLB1 头；头与 pack-loader-payload.py 格式一致。不得修改 LBA64 IDB 或其他任意地址。
- 上位机先备份完整129扇区到新文件，然后上传、提交并独立比较 RLB1 header/body。CRC32 不是签名，限可信物理调试连接。
- 不自动 reboot，不重试。不具备断电原子性：写正文后旧头可能失效，单槽损坏需要 MaskROM 恢复；不能保证掉电回滚。若未来需要原子更新，须升级 CODE471 支持双槽与提交选择。

## 构建

保留 build/flash、build/iram-rw 与 build/iram-ddr-dma，不覆盖。使用 cold RW 手册中完整配置，将目录改为 build/iram-update，并增加 -DLOADER_SELF_UPDATE=ON：

```sh
cmake -S . -B build/iram-update \
  -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON \
  -DLOADER_IRAM=ON -DLOADER_USB_MST23=ON -DLOADER_USB_DMA_DDR=ON \
  -DLOADER_COLD_RW_TEST=ON -DLOADER_SELF_UPDATE=ON -DLOADER_DISPLAY=OFF \
  -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON \
  -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON \
  -DEMMC_WRITE_TEST_LBA=65536 -DEMMC_WL_SECTORS=1024 \
  -DEMMC_ERASE_TEST_LBA=65536 -DEMMC_WL_FAST_VERIFY=ON \
  -DEMMC_WL_TUNED_VERIFY=ON -DEMMC_WL_CACHE_VERIFY=OFF
cmake --build build/iram-update -j
cmake --build build/rkboot -j
```

首次安装使用旧 MaskROM 可写 Loader，避免未经回归的 IRAM 热跳转：

```sh
sudo build/rkboot/rkboot boot build/flash/bin/code471.bin build/flash/bin/code472.bin
sudo build/rkboot/rkboot write 2048 build/iram-update/bin/loader-payload.bin --yes
```

正常冷启动，检查 USB/HS200/MST23 和冷启动写擦窗口。确认无重要操作、供电稳定，先用同一镜像做自更新回归：

```sh
D=$(mktemp -d "$HOME/rk3588-update.XXXXXX")
sudo build/rkboot/rkboot update-loader build/iram-update/bin/code472.bin "$D/old-slot.bin" --yes
```

成功应出现 LOADER UPDATE + READBACK PASS。保留备份，再断电正常启动并用 ls/info/usb probe 验证。首次同镜像只验证更新流程；后续可用有明确版本标识的新镜像验证更新确实生效。

失败时不要重启或自动重试；如果必须恢复，进入 MaskROM 加载已验证的 build/flash writer，执行：
```sh
sudo build/rkboot/rkboot write 2048 "$D/old-slot.bin" --yes
```
备份为完整129扇区，仅覆盖原固定槽。也可使用已知可启动的 loader-payload.bin 恢复。不得执行 erase-all。没有硬件实测之前不要将此功能视作稳定发布。

## 实机验证记录（2026-12-03，376890b）

固件及 C 上位机编译通过。旧 MaskROM RAM writer 安装 build/iram-update/bin/loader-payload.bin：109/109 扇区，WRITE + READBACK PASS。随后运行支持 UPD1 的 Loader，使用 update-loader 对同一 CODE472 进行更新：完整旧槽备份129/129扇区，上传 CRC32 PASS（55296 bytes，5b794d9d），LOADER UPDATE + READBACK PASS。说明专用更新协议、固定槽正文及头的写入校验和主机独立比较已实机通过。更新后断电冷启动尚未报告，异版本升级、掉电容错、双槽回滚尚未验证。保留本次 old-slot.bin 及原 MaskROM 救援写入器。

### 更新后启动检查

随后用户报告 rkboot ls 识别 003:042 2207:350b 自研 Loader，info 返回 61472768 扇区 (29.31 GiB)、擦除组1024扇区。按上一轮要求执行的更新后启动检查通过；本次未附完整冷启动 UART 日志，尚不能独立确认断电过程，异版本更新和掉电容错仍待验证。

## 日常预设

后续正常启动支持 UPD1 的 Loader，无需进入 MaskROM。使用 `cmake --preset daily`、`cmake --build --preset daily -j`，通过新上位机 update-loader 更新 CODE472，保留旧槽备份并在 UART 核对新 Build tag。详见 [日常开发手册](daily-development.md)。

### 异版本更新通过

ad8c7a6 日常预设实机上传55296 bytes，RLB1 正文与头写入校验 PASS，随后完整 DDR 冷初始化、flashboot CRC32 PASS、Build tag: daily-20261203-01 及 RockUSB ready。异版本自主更新闭环确认，单槽断电容错仍未验证。
