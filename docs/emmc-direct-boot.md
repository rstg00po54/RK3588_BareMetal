# 自研 eMMC 直接启动第一阶段

DDR_LARGE_SRAM=ON 已验证 128KiB MaskROM 传输。新增 DDR_EMMC_BOOT=ON，链接已实测 eMMC 低速驱动；DDR 完成后从 eMMC 用户区 LBA2048 读取 RLB1 头及 CODE472，校验头和 payload CRC32、入口、长度及 DDR guard，再停止旧 USB 并直接跳转 0x05000000。不返回 BootROM。缺失镜像或校验失败回到原 USB 接管路径。当前仍需先通过 MaskROM 发送 CODE471；没有修改 IDB，未实现上电自动加载 CODE471。真正 Flash 冷启动时 USB 时钟/复位状态仍需核对。无自动写入代码，先使用已验证写入 Loader 安装独立 payload。LBA2048..2176 会覆盖旧数据，仅用于当前无需保存 Android 的实验板；若写入窗口不包含该区，禁止扩大范围后盲写，先按已有配置构建安装 Loader。首次实验使用只读常驻 Loader。2026-12-03 实机回归：0fe040d，用户 UART 确认 SRAM 128KiB、DDR 4GiB、PIO eMMC 识别、CODE472 CRC32、直接跳转、HS200/ADMA2、RockUSB 和 Shell 全部通过。未验证上电自动启动。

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


## 第二步：独立上电启动

DDR_EMMC_BOOT=ON 额外生成 idbloader.img，仅包含 RKNS 非安全启动头和
CODE471，格式参照 https://github.com/DualTachyon/rk3588-tools 的
rk-packsign --rkss --471 单镜像路径。头部与镜像分别 SHA256。
不包含第二阶段，也不返回 BootROM。CODE472 仍位于 LBA2048。
不改 OTP、安全启动、eMMC boot0/boot1/RPMB。首次测试只写一份 IDB
到用户区 LBA64；若 SPI/SD 或其他 IDB 副本优先启动，先排查实际介质。
本板已实测 USB 下载后的直接 eMMC 路径，真正 eMMC 上电启动的 ROM
入口、USB 时钟/PHY 初始状态及软件复位后的 DDR 冷态检查尚待实测。

```sh
git pull --ff-only
cmake --build build/emmcboot -j
python3 tools/pack-idb.py --selftest
```

先确认已保存并验证 LBA2048 的 payload，不要重新全盘擦除。
使用既有 RAM-only 写入 Loader，必须确认写入窗口包含实际 IDB 扇区。
若当前显示已初始化，先断电 MaskROM，再加载写入 Loader；否则可热加载。
```sh
n=$(($(stat -c %s build/emmcboot/bin/idbloader.img) / 512))
sudo build/rkboot/rkboot read 64 "$n" old-idb.bin
sudo build/rkboot/rkboot write 64 build/emmcboot/bin/idbloader.img --yes
```

WRITE + READBACK PASS 后，解除 MaskROM 强制状态，断开 USB 数据线并
正常断电再上电，先观察 UART。无需主机上传；必须确认 SRAM 标记、
DDR 四通道、flashboot CRC32 和 resident shell，随后再接 USB。
若无日志或卡在 USB 初始化，用硬件 MaskROM 恢复已知 RAM-only Loader；
不要反复擦除。先确认冷启动，再测试 UART reboot 或 rkboot reboot。

冷启动实测：bdd9276 从 LBA64 执行 CODE471、DDR4GiB、LBA2048 读取/CRC/跳转、CODE472 eMMC HS200 自检均通过，但 DWC3 DEPCMD0 0xc80c=0x401 超时。修复方向：USB2 PHY 低功耗位清除（SUSPHY/ENBLSLPM），UART Shell 不依赖 USB 枚举；若 USB 失败且能确认停止 DMA，则进入 UART-only，保留 eMMC 状态及 reboot。仍需冷启动复测，可能需要进一步独立初始化 USB2 PHY/时钟。

实机回归 5c0abd7：Flash 上电后进入 UART Shell，DDR/eMMC 均正常；USB2 SUSPHY/ENBLSLPM 原本为零（0x40102400），端点命令仍超时。新增 PHY0 GRF/CRU 冷态检查与退出 SIDDQ/suspend/reset，参考 Linux RK3588 USB2 PHY 驱动；同时采用 DTS UTMI wide 及 dis-u2-freeclk-exists-quirk。仍需实机验证，保留 UART-only fallback。

实机回归 b5c5e49：PHY0 GRF clock=0x7066、analog=0xd00、suspend=0x200、reset=0，UTMI status=0x8c0；修改 DWC3 GUSB2PHYCFG 后 DEPCMD0 仍超时。U-Boot RK3588 修复 9d39a56922878562b263e45f45523021cf5e7789 说明 USB2-only 需要 USB3OTG0_CON1=0x0188 将输入时钟从 PIPE 切至 UTMI。新增停止 DMA 后的该配置及读回检查、二次 device reset；不写 OTG1，不修改 DDR/eMMC。实际 USB 冷启动尚待验证。

实机回归 f05b0bd：UTMI 输入时钟切换成功，DWC3 端点命令不再超时，UART shell 保持运行，但 Windows 无法取得设备描述符，串口 debug 拔插无新事件。新增 USB 诊断计数/初始事件记录及 UART 命令 usb retry8、usb retry16，默认采用冷态 8bit turnaround=9，16bit turnaround=5 可在未配置且无活动应用/热载时重新试验；不改变 UTMI 输入时钟选择与其他 PHY 位。两种配置均保留 U2_FREECLK_EXISTS 清零。仅在停止 DMA 后重新初始化 USB，不重启 DDR/eMMC，不改 Flash。未实机验证。

实机回归 c60eb0a：出现 18 个设备事件（9 次 reset、9 次 connect done），SETUP 仍为零，事件环能够接收设备事件。与旧可枚举代码相比，新版在两个位宽中均强制清除 GUSB2PHYCFG bit30（U2_FREECLK_EXISTS）。本次默认恢复 8bit/bit30=1，保留已验证 UTMI 时钟选择。UART usb retry8、usb retry16 保持 bit30=0，新增 usb retry8free、usb retry16free 为 bit30=1；四种可原地对照。未验证实际枚举，不修改 EP0 状态机和 DDR/eMMC。

实机回归 69de18c：8/16bit、bit30=1 仍无 SETUP；之前 c60eb0a 已收到 9 次 reset/connect，证明设备事件 DMA 并非完全失效。新增参考 Linux dwc3_gadget_conndone_interrupt 的 EP0 IN/OUT SETEPCONFIG MODIFY（HS/FS 64 字节），保留已 armed SETUP TRB 和现有资源分配；记录 STARTTRANSFER 命令返回值/资源索引、FIFO/总线配置及 modify 次数。没有再调整 PHY 参数；当前无 connect 事件的情况下该修改不会触发，仍需比较真实主机插拔事件。未实机验证。

## USB 冷启动寄存器对照

281e114 实机：EP0 STARTTRANSFER 返回 0x6，资源索引 0，事件计数为 0，Connect Done MODIFY 未执行。资源索引是否异常需对照已知可枚举路径，不单独据此判定。新增 UART `usb regs`，记录固定白名单内 CRU/GRF/DWC3 寄存器的 CODE472 初始、EP0 armed（RUN 前）、实时三列值；不执行任意地址访问。第一列初始值已是 CODE471 交接后，非原始 BootROM 寄存器。新增 CMake LOADER_USB_LEGACY=ON 作为 RAM-only 对照构建，恢复旧版 USB halt/reset 在 eMMC 初始化之前、保留 PHY 原配置、不切换 UTMI 时钟、不执行 Connect Done MODIFY。该构建仍保留新版诊断和独立 UART Shell，不是逐字节旧二进制；禁止作为 Flash 冷启动固件烧写，尚未实机验证。用原 build/flash CODE471 下载对照 CODE472，成功枚举后执行 usb regs。再对正常 build/emmcboot 的 CODE472 执行 usb regs。对照时保留相同 eMMC/显示编译参数及主机连接。未修改 CODE471 或 IDB。

实机对照 599e46e：RAM legacy High Speed / RockUSB ready，EP0 STARTTRANSFER 同样返回 0x6。两组 armed 值的主要静态差异：USB2PHY_GRF_CON4(fd5d0010) 0xc vs 0、USB3OTG0_CON1 0x1100 vs 0x0188、GUSB2PHYCFG 0x00101408 vs 0x40102400、GUSB3PIPECTL0 0x010e0002 vs 0x010c0002。CON4 bit3 sft_vbus_sel、bit2 sft_vbus，Linux phy-rockchip-usbdp.c 的 RK3588 bvalid_grf_con 位域为 [3:2]，参考 https://lists.openwall.net/linux-kernel/2025/06/20/1018 。本次仅在物理 BVALID 已报告为1且未选软件控制时，设置 CON4[3:2]=3，验证读回；不驱动 VBUS 供电，不更改位宽、PIPE、EP0 或 legacy 模式。固定设备模式的诊断，尚未验证，断开后状态恢复另行处理。若仍失败，先用 usb retry16 验证 RAM 的 GUSB2PHYCFG 配置，再研究 PIPE SUSPHY 和时钟选择。保留 build/usbref 与 build/flash 原件。

## 参考 BSP 的 USB2 冷启动配置

源码核对：
- Rockchip U-Boot next-dev [DWC3 core.c](https://github.com/rockchip-linux/u-boot/blob/next-dev/drivers/usb/dwc3/core.c)：dwc3_core_init 在设备复位后调用 dwc3_core_soft_reset，后者使用 GCTL.CORESOFTRESET 与两条 PHY PHYSOFTRST；USB2-only 时对 >=2.50a 设置 GUCTL1.DEV_FORCE_20_CLK_FOR_30_CLK(bit26)。本次只补后者，不同时引入全局/PHY 复位，保留已验证的时钟切换；全局复位需要单独确认时序。
- 主线 Linux [rk3588-base.dtsi](https://github.com/torvalds/linux/blob/master/arch/arm64/boot/dts/rockchip/rk3588-base.dtsi)：OTG0 phy_type=utmi_wide，dis-u2-freeclk-exists-quirk；与正常 RAM 的 0x00101408 相符，默认改为 16bit/freeclk=0。
- Rockchip Linux develop-6.1 [USB2 PHY](https://github.com/rockchip-linux/kernel/blob/develop-6.1/drivers/phy/rockchip/phy-rockchip-inno-usb2.c)：rk3588_phy_cfgs 给出 bvalid_grf_con 0x10[3:2]、bvalid_phy_con 0x8[1:0]；pipe_phystatus=0x0189 仅在板级 rockchip,sel-pipe-phystatus 启用时使用，不直接改写为该值。
- 原 RAM legacy 构建保持原配置与原时钟行为，仅新增 GUCTL1 只读快照。GUSB3PIPECTL.SUSPHY 在不同 BSP/阶段的处理有区别，暂不直接照抄 RAM 值。
未实机或交叉编译验证。保留先前 VBUS 诊断修正。后续如果失败，优先核对 GUCTL1 entry/armed、板级 PHY 供电与复位时序，不改 DDR/eMMC。

实机 a1f452c：VBUS control=0xc，UTMI16=0x00101408，GUCTL1=0x0404018a 均成功读回，但日志仍未出现 RockUSB ready。新增参考 Rockchip U-Boot next-dev drivers/usb/dwc3/core.c 的 dwc3_core_soft_reset：在 OTG0 device reset 完成、DMA 已停止后，清除旧 event buffer / DALEPENA，再置 GCTL[11]、GUSB3PIPECTL0[31]、GUSB2PHYCFG[31]，等待100ms，解除两个 PHY 接口复位，再等100ms，解除 core reset，检查位清零及 device halted。后续仍按原流程配置 UTMI/GUCTL1/event/EP0。仅非 legacy 路径执行；未重置共享 USBDP 模拟模块，未改 DDR/eMMC/IDB。尚未交叉编译或实机验证。若仍无事件，比较新版 usb regs 与同版本 legacy 快照的 GUCTL1 和控制器状态，并继续验证板级 PHY/VBUS 角色控制，而非重复调整位宽。

实机 77d6f42：DWC3 core/PHY interface reset PASS，VBUS/UTMI/GUCTL1 正常读回，未见 RockUSB ready。Rockchip kernel develop-6.1 rockchip_usb2phy_power_on 对 RK3588 OTG 退出 suspend 还执行 SoC PHY reset；rst-rk3588.c 映射 SRST_OTGPHY_U3_0 到 PMU1CRU reset4 bit7 (fd7f0a10)，新增在控制器 halt 后、第二次设备软复位前脉冲该位，检查 assert/deassert 并等待 UTMI 3ms。另提供 UART usb retrybsp（16bit/no freeclk/USB3OTG0_CON1=0x0189）以对照 BSP rockchip,sel-pipe-phystatus 选择；usb retry16 恢复 0x0188。尚未确认具体板级 DTS 是否需要此可选项，不作为默认。legacy 不变，DDR/eMMC/IDB 不变。未交叉编译及实机验证。

## USB 硬件初始化重构（U-Boot BSP）

daf2579 实机的 0x0188 和 0x0189 均未见 RockUSB ready。停止把多个初始化步骤分散在 usb_main 中。新增 drivers/usb/rk3588_usb2_hw.c/.h，使用现有 MMIO/日志/定时器接口，与 RockUSB 协议隔离。USB HW 1/5：OTG0 时钟与 ACLK 父门控、APB/OTG reset 解除；2/5：按照 vendor USB2 PHY tuning 无条件执行本地模拟复位、SIDDQ、suspend 配置、HS 电压/预加重、固定 device IDDIG、480MHz clock 和 PHY power-on reset；3/5：在 DMA 已停止后脉冲 SRST_A_USB3OTG0、设备复位及 core/PHY interface reset；4/5：USB2 专用时钟、UTMI/quirk、100ms 稳定延迟、device mode；5/5：先恢复物理 BVALID 检测，若有效则按 U-Boot udphy_usb_bvalid_enable 配对设置 PHY CON2[1:0] 与 GRF CON4[3:2]，清空 device enable 后交给 gadget 层。增加 BSP DEVTEN mask 和 RUN 后 HALT 清除检查。

来源：[Rockchip U-Boot core.c](https://github.com/rockchip-linux/u-boot/blob/next-dev/drivers/usb/dwc3/core.c)、[dwc3-generic.c](https://github.com/rockchip-linux/u-boot/blob/next-dev/drivers/usb/dwc3/dwc3-generic.c)、[USB2 PHY](https://github.com/rockchip-linux/u-boot/blob/next-dev/drivers/phy/phy-rockchip-inno-usb2.c)、[USBDP](https://github.com/rockchip-linux/u-boot/blob/next-dev/drivers/phy/phy-rockchip-usbdp.c)、[Rockchip kernel USB2 PHY](https://github.com/rockchip-linux/kernel/blob/develop-6.1/drivers/phy/rockchip/phy-rockchip-inno-usb2.c)、[mainline clocks](https://github.com/torvalds/linux/blob/master/drivers/clk/rockchip/clk-rk3588.c)、[mainline resets](https://github.com/torvalds/linux/blob/master/drivers/clk/rockchip/rst-rk3588.c)。

限制：仅 USB2 peripheral，不实现 USB3 PMA/DP lane、板级 Type-C/CC 角色与 regulator、USB power-domain 的独立上电、自动热插拔恢复；保留现有可工作的 64-byte EP0 与 RockUSB 协议，不照搬 U-Boot 的 SS 初始包长。假设 USB power-domain 可访问（两组快照 GSNPSID 均正常）。未改 CODE471、IDB、DDR、eMMC。LOADER_USB_LEGACY 保留 RAM 接管流程，不覆盖 build/flash 或 build/usbref。未实机验证。

复核：采样原始 BVALID 前将 PHY CON2[1:0] 恢复为实机初始值 0，而不是 U-Boot 软件控制关闭编码 2（可能强制无效）。有物理 VBUS 时才使能软件路由；没有 VBUS 时保留物理检测。

实机 91dfb14 同一 CODE472 对照：eMMC 启动 event/reset/connect/setup=0；旧 build/flash CODE471 MaskROM 下载同一 CODE472 成功 High Speed/RockUSB ready，events=80，device=6，reset=1，connect=1，setup=16。RAM 路径 CODE471 已完成 USB 枚举，eMMC 路径直接 PIO load/jump，且 CODE471 构建配置不同。不能据此直接认定 DMA firewall 问题。增加 UART usb probe：在正常事件循环中临时开启 DEVTEN.SOFEN(bit7) 100ms，统计 SOF(type7) 和全部事件增量、前后 frame、GBUSERRADDR0/1；恢复原事件 mask，保留现有 EP0/批量处理。无 SOF 仍不能单独证明 DMA 故障，需结合真实主机 SOF/插拔状态。增加只读总线错误及 LTSSM 快照。未改 PHY、DDR、CODE471 或 IDB。未交叉编译/实机验证。

实机 a9c63df：RAM 已完成 High Speed/RockUSB ready；usb probe 100ms 得到 803 个 SOF 事件，GBUSERRADDR0/1=0，证明 RAM 环境事件 DMA 正常。之后 rockusb unsupported; no storage access / final halt pass，rounds=2，原实现对未知带数据 CBW 返回 0，导致控制器主动停止。新增无条件记录 opcode、方向、请求长度及 CDB 字节；对落入 unknown 分支的 data-IN 请求发送 ZLP 终止数据阶段，再发送 failed CSW，保留完整 residue，不伪造数据；未知带数据 OUT 仍停机拒绝，不开放存储访问。仅修改通用 unknown 分支，不改变有效命令、写入边界、USB 硬件或 SOF 诊断。尚未确认实际未知 opcode 或方向，ZLP/CSW 兼容性尚未实机验证；若仍 halt，查看新日志。eMMC 冷启动 SOF 数据仍待确认。

实机冷启动：SOF delta=0，frame 0x1049->0x1376（+813），GBUSERRADDR0=0x02002200（EP0 TRB）；RAM SOF=803、frame+813、GBUSERRADDR=0。冷启动错误在 EP0 STARTTRANSFER 后/armed 快照即出现，非 CPU DDR 校验能覆盖的问题。U-Boot RK3588 arch_cpu_init 配置 DDR/SYSMEM master 权限；TF-A secure.h 定义 DDR base 0xfe030000 region16/master42/control1，SYSMEM 0xfe038000 region8/master43/control1，DSU 0xfe010000 region16/master2/control4。新增 usb fw，只读打印上述寄存器地址和值及 USB 总线错误。不得盲目照搬 U-Boot 对其他 master 的放行；先对照相同 CODE472 RAM/eMMC 状态并确认 USB master 编号。未改变任何权限、PHY、DDR、IDB、写入策略。未交叉编译/实机验证。

## IRAM resident / USB DMA 对照（LOADER_IRAM=ON）

不变更原 DDR 版和已验证的 build/flash 救援写入器。CODE471 大 SRAM CODE/STATE 保留 0xff001000..0xff0c0fff。CODE472 由现有 DDR staging 0x05000000 重定位到 0xff0c1000，代码/BSS 上界 0xff0d7000，24KiB 独立栈到 0xff0dd000；所有 USB DMA（事件环 0xff0dd100，EP0 TRB 0xff0dd300，SETUP 0xff0dd340，DATA 0xff0dd380，bulk TRB/小缓冲等）使用同一偏移布局。64KiB 大 USB IN 缓冲 0xff0de400，前后哨兵；最大地址 0xff0ee440 以下，避开 0xff0f0000..0xff0fffff。链接期 ASSERT 检查代码、BSS、栈与 DMA 不重叠，仍限制 CODE472 64KiB 传输。USB 所有 DMA 地址均为 SRAM，eMMC 仍保留已实测 DDR ADMA2 共享缓冲，CPU 完成大数据复制后 USB IN；首轮只读配置，禁止写入/擦除构建，避免遗漏写入 DMA 路径。DDR hotload staging、应用及显示仍保留，暂非完全 DDR-free。CODE471、IDB、DDR 和 firewall 权限未修改。SRAM 尾部 CPU/DMA 可访问性仍须实测；未交叉编译或实机验证。

```sh
cmake -S . -B build/iramboot -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON -DLOADER_IRAM=ON -DLOADER_DISPLAY=ON -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON
cmake --build build/iramboot -j
# MaskROM RAM 对照: old build/flash CODE471 + build/iramboot CODE472
# 冷启动安装: old build/flash CODE471+CODE472 writer, only LBA2048 payload
```

## Master 23 冷启动权限 A/B 对照

同一 IRAM CODE472 实机 RAM/eMMC 快照：0xfe03009c、0xfe03809c（MST23）冷启动均 0xffffffff，MaskROM 下载均 0xffff0000；0xfe0380a8（MST26）冷 0x0000ffff、RAM 0xffffffff；其他已读 firewall 项一致。IRAM 冷启动 GBUSERRADDR0=0xff0dd300（EP0 TRB），RAM=0；DDR 冷启动此前 0x02002200。MST23 为 USB master 的强候选，尚需实机验证，MST26 不改。LOADER_USB_MST23=ON 为显式只读非 legacy 自主启动诊断，默认关闭。在 USB 硬件初始化后且控制器停止、事件环编程前，仅将两处 MST23 的低16位设为正常 MaskROM 观测值0，保留高16位、所有其他 master、region map、enable；先校验两个旧值，回读异常尝试恢复并停止 USB。该权限范围大于 DMA 缓冲区，不是生产安全策略。下一步若通过，再确认最小权限/区域，保持 IRAM 架构。无 CODE471/IDB、DDR 训练或 PHY 修改，未交叉编译/实机验证。

```sh
cmake -S . -B build/iramboot -DLOADER_USB_MST23=ON
cmake --build build/iramboot -j
# 先使用已知可写的 build/flash/bin/code471.bin + build/flash/bin/code472.bin 进入 MaskROM RAM writer
# 只写 LBA2048 的 build/iramboot/bin/loader-payload.bin，再断电正常启动
```

### 实机通过记录（2026-12-03，d7f58a4）

LOADER_IRAM=ON、LOADER_USB_MST23=ON，从 eMMC LBA2048 的 RLB1 payload 自主冷启动：CODE472 entry=0xff0c1000，event ring=0xff0dd100，EP0 TRB=0xff0dd300，大缓冲=0xff0de400。MST23 两处从 0xffffffff 回读为 0xffff0000，USB MST23 policy PASS，随后 USB High Speed / RockUSB ready。usb probe 100ms：SOF=0x323（803），all events=0x323，frame 0x1a44 -> 0x1d71，GBUSERRADDR0/1 均为 0。Ubuntu VMware 内 rkboot ls 识别 2207:350b 自研 Loader，info 返回 61472768 扇区、29.31 GiB，read 2048 128 /tmp/iram-read.bin 完成 128/128。此为冷启动枚举及 64KiB 实际读取完成的证据；文件内容尚未与原 payload 比较，重复冷启动、长时间吞吐和 IRAM 写入版未验证。保留现有选项和已验证的救援写入器，不修改权限范围或代码。后续先 cmp payload 前64KiB，再做重复冷启动和 DDR DMA 独立对照，最后研究最小授权。

### 第二阶段：独立验证 DDR DMA（不改变已通过的 IRAM 版本）

新增 LOADER_USB_DMA_DDR=ON（默认 OFF，仅允许 LOADER_IRAM=ON 且 LOADER_USB_MST23=ON）。保持 CODE472、BSS、栈在 IRAM，保持两处 MST23 已验证权限、DDR 初始化、PHY、只读存储策略和 eMMC ADMA 完全不变。仅将全部 USB DMA 地址切回原 DDR 布局，64KiB 读取直接使用 eMMC DDR 缓冲，取消 IRAM 拷贝。原 IRAM 版默认行为不变。此对照验证 USB DMA DDR 访问是否随权限修复恢复，不代表最小权限已确定。未交叉编译及实机验证。

```sh
cmake -S . -B build/iram-ddr-dma -DDDR_LARGE_SRAM=ON -DDDR_EMMC_BOOT=ON -DLOADER_IRAM=ON -DLOADER_USB_MST23=ON -DLOADER_USB_DMA_DDR=ON -DLOADER_DISPLAY=ON -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON
cmake --build build/iram-ddr-dma -j
# 先保存已验证 build/iramboot/bin/loader-payload.bin，不重新编译或覆盖
# MaskROM 使用旧 build/flash CODE471 + CODE472 写入器，仅更新 LBA2048
# 冷启动后 usb probe / rkboot ls / info / read 2048 128
# cmp -n "$(stat -c %s build/iram-ddr-dma/bin/loader-payload.bin)" build/iram-ddr-dma/bin/loader-payload.bin /tmp/ddr-dma-read.bin
# 该镜像通常小于 64KiB，仅比较原 payload 的真实长度，不能强制比较64KiB。
```

### DDR USB DMA 对照实机通过（2026-12-03，33834a9）

独立 build/iram-ddr-dma 构建：LOADER_IRAM=ON、LOADER_USB_MST23=ON、LOADER_USB_DMA_DDR=ON。旧可写 RAM Loader 将 payload 写入 LBA2048，105/105 sectors，WRITE + READBACK PASS。断电后由 eMMC 自主启动，RLB1 CRC32 PASS，CODE472 entry=0xff0c1000，DDR event ring=0x02002000，EP0 TRB=0x02002200，大数据共享缓冲=0x02130000；MST23 两处 0xffffffff -> 0xffff0000，policy PASS，随后 High Speed / RockUSB ready。冷启动 rkboot ls 识别 2207:350b，read 2048 128 /tmp/ddr-dma-read.bin 完成 128/128 sectors；cmp 按 payload 实际大小比较得到 DATA VERIFY PASS（105 sectors=53760 bytes，非全部128 sectors）。usb probe 100ms SOF=0x323（803），all events=0x323，frame 0x2294->0x25c1，GBUSERRADDR0/1=0。至此两种 USB DMA 位置的冷启动均在 MST23 修复后通过，DDR 共享 ADMA 缓冲读取且内容验证通过；尚未验证冷启动写入、擦除、长时吞吐及最小权限。保持已验证配置与救援写入器，暂不修改驱动或默认开关。

### 自主启动写擦下一阶段

新增显式 LOADER_COLD_RW_TEST，复用已验证的 IRAM resident + DDR USB DMA + MST23 及原 RockUSB 写擦驱动。仅允许 LBA65536..66559，实际擦除组必须为1024扇区，关闭全盘擦除、低地址写擦、resident display 与旧低地址 MMU/DCache 优化。默认只读配置不变，尚未编译/实机验证。详见 [冷启动写擦验证手册](emmc-cold-rw.md)。
