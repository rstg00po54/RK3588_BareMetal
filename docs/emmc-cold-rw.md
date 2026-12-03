# eMMC 自主冷启动：写入与擦除验证

## 状态与设计

基线 `33834a9` 已在 RK3588S 4GiB 板上实测：CODE471 从 eMMC IDB 启动，训练 LPDDR4X 1848MHz，PIO 加载 LBA2048 的 RLB1；CODE472 在 IRAM 运行，MST23 权限修复，USB High Speed 枚举，64KiB 读完成，payload 53,760 字节内容比对通过。详见 [自主启动记录](emmc-direct-boot.md)。

本阶段仅打开一组明确的测试空间，不改变 CODE471、IDB、DDR 训练、PHY 或 MST23 设置。原有写入（RockUSB 0x15 / CMD24、CMD25）和擦除（0x25 / CMD35、CMD36、CMD38）路径及边界校验复用。USB 与 eMMC ADMA2 使用 DDR 共享缓冲，不额外复制大数据；代码、BSS、栈在 IRAM。

| 地址 / 范围 | 用途 |
|---|---|
| LBA64 起 | 自主启动 IDB，禁止写擦 |
| LBA2048 起 | RLB1 Loader payload，禁止写擦 |
| LBA65536..66559 | 本版本唯一写擦测试窗口，512KiB |
| 0xff0c1000..0xff0d6fff | CODE472 代码、BSS |
| 0xff0d7000..0xff0dcfff | CODE472 栈 |
| 0x02002000 | USB DDR 事件环 |
| 0x02002200 | EP0 TRB |
| 0x02120000 | eMMC ADMA 描述符 |
| 0x02130000 | eMMC/USB 共享数据 |
| 0x02150000 | 独立写入读回验证缓冲 |

每次写入最多128扇区；擦除必须从65536开始且实际卡擦除组为1024扇区。拒绝低地址写入、全盘擦除和越界写擦，不扩展请求范围。默认构建仍只读。

旧 scoped EL3 MMU/DCache 验证表只覆盖低地址 DDR，并要求页表本身低于 1GiB；不可用于高地址 IRAM resident。首轮保留 ADMA2 批量读回及配对内存比较，禁用旧缓存优化。resident display 与写擦仍互斥；独立 MIPI 应用不在本轮回归范围。

## 1. 独立构建

保留已经实测的 `build/flash`（可写救援）、`build/iramboot`、`build/iram-ddr-dma`，不要覆盖。

```sh
git pull --ff-only
cmake -S . -B build/iram-rw \
  -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON \
  -DLOADER_IRAM=ON -DLOADER_USB_MST23=ON -DLOADER_USB_DMA_DDR=ON \
  -DLOADER_COLD_RW_TEST=ON -DLOADER_DISPLAY=OFF \
  -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON \
  -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON \
  -DEMMC_WRITE_TEST_LBA=65536 -DEMMC_WL_SECTORS=1024 \
  -DEMMC_ERASE_TEST_LBA=65536 -DEMMC_WL_FAST_VERIFY=ON \
  -DEMMC_WL_TUNED_VERIFY=ON -DEMMC_WL_CACHE_VERIFY=OFF
cmake --build build/iram-rw -j
```

链接器限制 CODE472 镜像为64KiB，BSS/栈不得超出 IRAM 预留区。超限时停止，不扩大地址范围。此处是待实机验证的配置，并非已通过测试的写擦版本。

## 2. 首次安装

断电进入 MaskROM，使用之前可写救援版：

```sh
sudo build/rkboot/rkboot boot build/flash/bin/code471.bin build/flash/bin/code472.bin
sudo build/rkboot/rkboot write 2048 build/iram-rw/bin/loader-payload.bin --yes
```

仅更新 payload，不写 IDB。断电正常启动，预期串口出现 MST23 policy PASS、HS200、ADMA2、Write verification: batch ADMA2 self-test PASS、ERASE_GROUP_DEF enabled and verified、RockUSB ready、Cold RW scratch only。确认 `rkboot info` 返回擦除组1024扇区；异常立即停止。

## 3. 备份并验证冷启动写入

**以下测试会改写测试区域。必须确认该区域可被覆盖；若含有效文件系统或重要数据，不执行。** 备份路径用新的目录，保留到测试完成。测试文件为随机数据，不使用原固件镜像。

```sh
set -e
D=$(mktemp -d /tmp/rk3588-cold-rw.XXXXXX)
echo "$D"
R=build/rkboot/rkboot
sudo "$R" ls
sudo "$R" info
sudo "$R" read 65536 1024 "$D/before.bin"
test "$(stat -c %s "$D/before.bin")" -eq 524288
dd if=/dev/urandom of="$D/test.bin" bs=512 count=128 status=none
sudo "$R" write 65536 "$D/test.bin" --yes
sudo "$R" read 65536 128 "$D/readback.bin"
cmp "$D/test.bin" "$D/readback.bin" && echo "COLD WRITE VERIFY PASS"
```

应有 WRITE + READBACK PASS 和 COLD WRITE VERIFY PASS。断电再启动后，可重新读这128扇区，与 test.bin 比较，确认掉电保留。

## 4. 验证单组擦除

仅在写入验证通过且备份完好后执行。若换了终端，先设置 R 和 D 为上一节的实际路径。

```sh
sudo "$R" erase 65536 1024 --yes
sudo "$R" read 65536 1024 "$D/after-erase.bin"
python3 - "$D/after-erase.bin" <<'PY'
import sys
from pathlib import Path
data = Path(sys.argv[1]).read_bytes()
assert len(data) == 524288
print("擦除读回字节数:", len(data))
print("不同字节值:", sorted(set(data)))
PY
```

应检查串口 CMD35/36/38 完成和擦除后数据；不同 eMMC 擦除后的值可能不同，不假定一定为全零，也不把普通擦除视为安全销毁。最后按需恢复备份：

```sh
sudo "$R" write 65536 "$D/before.bin" --yes
sudo "$R" read 65536 1024 "$D/restored.bin"
cmp "$D/before.bin" "$D/restored.bin" && echo "RESTORE VERIFY PASS"
```

若写擦失败、串口报 storage disabled 或状态不确定，停止、冷重启，不盲目重试。需要恢复 Loader 时使用已验证的 MaskROM 救援写入器重写原 `build/iram-ddr-dma/bin/loader-payload.bin` 到 LBA2048。保留原 IDB。

## 5. 尚未完成

本版本不支持冷启动下覆盖 LBA2048 的固件更新，不允许擦除全用户区，不宣称已验证写擦。先完成本页测试，再单独设计只允许更新 RLB1 的固件更新接口（CRC/长度/边界、读回校验及恢复方案），最后考虑 IRAM 适配的缓存优化、权限缩小和单镜像。

## 实机验证通过（2026-12-03，8d19ad0）

自主冷启动 IRAM resident + DDR DMA + MST23：HS200/ADMA2、paired memory 批量校验自检、1024-sector erase group、USB 480Mbps 全通过。主机 read 65536 1024 备份完成；128 sectors 随机数据写入，WRITE + READBACK PASS；独立 read 128 与 cmp 得 COLD WRITE PASS；erase 65536 1024，ERASE COMMAND PASS；全组读回 524288 bytes，sorted(set(data))=[0]，最后恢复原 1024 sectors，WRITE + READBACK PASS。未做独立掉电保持或长时吞吐测试。下一阶段见 [Loader 自更新](loader-self-update.md)。
