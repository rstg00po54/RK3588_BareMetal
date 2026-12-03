# 日常开发与构建预设

## 使用边界

2026-12-03 的实机基线已通过 eMMC 自主启动、IRAM resident、DDR DMA、512KiB 测试窗口读写擦除、CODE472 同版本 USB 自更新与 182.5KiB MaskROM 单镜像下载。日常更新 CODE472 无需 MaskROM，前提是已经安装可运行的 UPD1 Loader；CODE471、IDB 或 DDR 初始化更改仍需独立启动验证和安装。单槽更新不具备断电回滚能力，保留 build/flash、build/iram-update、build/single 及旧槽备份，不覆盖。

## 预设

| 预设 | 目录 | 用途 |
|---|---|---|
| daily | build/daily | CODE472 + RLB1 + rkboot，默认日常更新 |
| single | build/preset-single | MaskROM 单镜像 + rkboot |
| readonly | build/preset-readonly | 只读 RLB1 + rkboot，含 resident display |
| daily-all（构建预设） | build/daily | 全部固件产物及 rkboot |

均需 CMake 3.20+、GNU AArch64 工具链、Python3、libusb、readline。默认无预设构建的安全选项不变。daily 与 single 保留实测的 HS200、ADMA2、MST23、IRAM、DDR DMA、限定写擦窗口；禁用旧 scoped MMU/DCache 和 resident display（两者尚未与该写擦配置完成回归）。

## 首次使用 daily：验证异版本更新

正常上电，不按 MaskROM，不执行 rkboot boot。

```sh
git pull --ff-only
cmake --preset daily
cmake --build --preset daily -j

R=build/daily/host/rkboot/rkboot
sudo "$R" ls
sudo "$R" info
D=$(mktemp -d "$HOME/rk3588-update.XXXXXX")
sudo "$R" update-loader build/daily/bin/code472.bin "$D/old-slot.bin" --yes
```

成功后应有 LOADER UPDATE + READBACK PASS；断电正常上电，UART 预期 Build tag: daily-20261203-01，ls/info 正常。新增标记仅影响 CODE472，不改变 ABI、IDB 或驱动初始化逻辑。以后可通过 `cmake --preset daily -DLOADER_BUILD_TAG=my-next-build` 自定义标记（最多48个 ASCII 字母数字、点、下划线和连字符）；下一次重新执行预设时会使用预设默认标记。

daily-20261203-01 已实机验证异版本更新及自主冷启动。后续版本以实际构建标记为准。失败停止，不自动重试或重启；参考 [自更新恢复流程](loader-self-update.md)。

## 其他构建

```sh
cmake --preset single
cmake --build --preset single -j
# 仅 MaskROM 模式下：
sudo build/preset-single/host/rkboot/rkboot boot build/preset-single/bin/loader.bin

cmake --preset readonly
cmake --build --preset readonly -j
# 只读镜像不支持 update-loader；不要将其作为日常可更新基线安装。
```

若需要独立 CODE471、IDB 或应用产物，执行 `cmake --build --preset daily-all -j`。单镜像和 IDB/RLB1 不可混用。旧双文件救援路径始终保留。

## 异版本更新实测通过（2026-12-03，ad8c7a6）

上传55296 bytes，CRC32 OK，正文与头分别写入读回，RLB1 verified PASS；随后完整 DDR cold init 四通道 4GiB、flashboot PIO CRC32 PASS、UART Build tag: daily-20261203-01、IRAM entry 0xff0c1000、HS200 ADMA2、MST23 policy PASS、USB High Speed / RockUSB ready，限定写擦窗口正常。日常 CODE472 免 MaskROM 更新闭环通过。

下一版 daily-20261203-02 收拢 CODE472 内存常量至 include/loader_memory_map.h，增加编译期边界检查；物理地址不改变，CODE471 不修改。尚未交叉编译或实机回归。详见 [内存布局](loader-memory-map.md)。

## 公共平台接口整理

用户报告 daily-20261203-02 RESET 重启后正常运行，IRAM、DDR DMA 地址与预期一致，HS200/ADMA2 自检和 USB 枚举通过；未提供独立读写回归结果。RESET 按钮与完整掉电不视为等价。daily-20261203-03 新增 loader_platform.h / loader_crc32.h，USB、eMMC、应用校验共用实现。保留各调用路径的轮询上限、写后 DSB 策略、延时单位和原 CRC32 参数。未改变已安装 CODE471/IDB，不需为本轮进入 MaskROM。注意 main.c 同时用于 CODE471 的低速 eMMC 构建，未来重建 IDB 需独立回归；本轮 daily 只更新 CODE472。尚未交叉编译或实机验证新版本。

## CODE472 启动分隔与日志级别

用户报告 daily-20261203-03 启动、版本标记、HS200 ADMA2 自检、MST23 和 RockUSB 枚举均通过，未提供独立读写回归。daily-20261203-04 将 CODE472 启动标题改为单行无前缀的 `=================RK3588 CODE472 LOADER v11.1======================`，与 CODE471 的 SYSTEM BOOT 分隔不同，便于区分两阶段。正常 USB PHY/DWC3/MST23/EP0/FIFO 寄存器值移至详细日志；五阶段、关键 PASS、存储能力和失败信息仍默认显示。失败诊断及 usb regs / usb fw / usb probe 显式输出保留。硬件初始化、读写寄存器顺序和超时参数未主动改动，减少 UART 输出可能影响时间分布，需实机回归。

临时在 UART 执行 log debug / log info 切换等级；若要从启动第一行就记录详细寄存器，构建时执行 `cmake --preset daily -DLOADER_VERBOSE_LOG=ON`。默认日常构建建议显式使用 `-DLOADER_VERBOSE_LOG=OFF`，避免沿用旧 CMake 缓存。此次不需要更新 CODE471/IDB，不需要 MaskROM。尚未交叉编译或实机验证 -04。

## 存储服务接口整理与日志版本号

用户报告 daily-20261203-04 RESET 后 CODE472 分隔符、五阶段 USB 初始化、HS200/ADMA2、MST23 与 RockUSB 枚举正常，简洁日志通过启动回归。daily-20261203-05 去掉 UART 标题及前缀的 v11.1，保留 Build tag；USB bcdDevice、协议能力标记与主机兼容判定保持原值。新增 include/loader_emmc.h，统一 USB、eMMC 实现、CODE471 flashboot 的存储服务声明，不改变函数名、签名、写擦权限或调用路径。CODE471 仅源码声明整理，已安装 IDB 不变。新版本待交叉编译和实机验证。

## BOT 编解码独立模块

用户报告 daily-20261203-05 固件自更新、flashboot CRC32、HS200/ADMA2、MST23、USB 枚举与新日志前缀正常。daily-20261203-06 将 CBW 校验/解析、CSW 编码、小端字段操作移至 drivers/usb/usb_bot.c/.h。保留原 CBW 31字节、LUN0、CDB长度1..16、方向保留位为0的校验；无效包仍拒绝，RockUSB 命令权限、DMA、状态机与 USB 描述符不变。主机构建增加 usb_bot_test 与 CTest，覆盖有效/无效 CBW、CSW 精确字节及两侧哨兵；执行 `(cd build/daily/host/rkboot && ctest --output-on-failure)`；兼容不识别 --test-dir 的旧 CTest，也可直接执行 build/daily/host/rkboot/usb_bot_test 和 build/daily/host/rkboot/rkboot selftest。新增模块尚未交叉编译及实机回归。仅更新 CODE472 即可。

编译回归：用户报告 -06 CODE472 55244 bytes、RLB1 55808 bytes / 109 sectors，主机 usb_bot_test 与 rkboot 均构建成功。原 ctest --test-dir 命令实际显示仓库根目录且未发现测试，改为进入主机构建目录后运行；测试结果及 -06 实机启动仍待报告。

## USB 描述符与 SETUP 解析拆分

daily-20261203-06 实机更新、flashboot CRC32、版本标记、USB HS 枚举通过，主机 info 返回 61472768 扇区、29.31 GiB、擦除组1024扇区。两项主机测试均通过。daily-20261203-07 新增 usb_descriptors.c/.h，将描述符及 SETUP 解码移出常驻驱动，保留全部描述符字节、HS/FS 选择、Other Speed 类型修正、wLength 截断与原 EP0 状态机。新增 usb_descriptors 主机测试，验证实际描述符字节与速度选择、SETUP 小端字段。尚未交叉编译或实机验证 -07；本轮不修改 CODE471、DMA 地址、USB 命令权限或控制端点状态机。

## DWC3 端点命令及 TRB 模块

用户报告 daily-20261203-07 flashboot CRC32、版本标记、eMMC/USB 初始化及 480Mbps 枚举正常；未附该版 CTest 或独立 info/read 结果。daily-20261203-08 新增 dwc3_ep.c/.h，独立端点命令与 TRB 构造。保留 PHY 唤醒、参数寄存器写顺序、两个50ms等待、错误日志、EP0 result 记录和 STARTTRANSFER 前 DSB。EP0、Bulk、写入 OUT 共用 TRB 构造；缓冲区、权限、状态机不变。新增 dwc3_ep_model 主机模拟测试覆盖寄存器顺序、legacy、两处超时、命令错误、64位地址及 TRB 哨兵。尚未编译或实机验证 -08。回归应执行全部主机测试、info、USB probe 与独立只读 cmp，再继续拆分状态机。

## 软件复位修正（daily-20261203-09）

-08 自主启动和 USB 枚举通过，用户软件 reboot 触发 CRU first global reset 后重新进入 CODE471，但冷态检查在 0xfd58a208 读到 0x32c512c5，拒绝 DDR 重训。硬件 RESET 已验证能启动。不能删除冷态检查。

对照 RK3588 TRM CRU_GLB_RST_CON（0x0c10）及 TF-A `plat/rockchip/rk3588/drivers/soc/soc.c` 的 system_reset_init：first global reset 应配置联动 PMU。新增共用 system_reboot()，仅 RMW 设置 bit3/bit2（0x0c），读回验证，保留其它复位源配置，再触发原 first global reset 0xfdb9。USB 路径须确认 halt；失败清 pending，不自动重复触发。UART version 命令也移除旧 v11.1，报告实际 Build tag。

依据：https://github.com/ARM-software/arm-trusted-firmware/blob/master/plat/rockchip/rk3588/drivers/soc/soc.c 。本轮只试 PMU 联动，未修改 PMU reset 输出、PMIC 或 DDR 冷态检查，不保证等价于硬件 RESET。先使用硬件 RESET 恢复旧 Loader，再 USB 更新 -09，使用硬件 RESET 启动新版，确认版本及 info 后单独执行 reboot 并记录 CRU before/after 和完整 CODE471 日志。若仍 not cold，使用硬件 RESET 或断电恢复，下一轮核查 PMU/板级复位链。尚未编译或实机验证，不自动将 reboot 串入更新脚本。

## 软件复位输出链补全（daily-20261203-10）

-09 实测 CRU_GLB_RST_CON 从0变为0x0c，软件复位后仍在 0xfd58a208 读到0x32c512c5，not cold map。仅 PMU 联动不足。对照 Rockchip TF-A system_reset_init()，补全 PMU1GRF_SOC_CON1 reset width、PMU1SGRF_SOC_CON0 reset output enable（沿用 TF-A 的三位输出使能，不额外开启 watchdog/TSADC 复位源）、PMU1GRF_SOC_CON7 hold、PMU1SGRF_SOC_CON14 hold、GPIO0_A1 TSADC_SHUT_M0 iomux。每项高半字写掩码并读回；任何失败不触发 CRU reset。公开 LubanCat-4 原理图第5、9页显示 TSADC_SHUT 与 nPOR、RK806 RESETB 相连（实际板版本待确认）。不写 RK806、电压或 DDR 寄存器，不删除 CODE471 冷态检查。新版仍需交叉编译和实机验证，先硬件 RESET 恢复，更新后硬件 RESET 启动 -10，再单独执行 reboot；记录完整 route before/after 和启动日志。如果仍不成功，停止重复测试、核实实际板级 RESET 连接及 RK806 reset mode。

参考：https://github.com/ARM-software/arm-trusted-firmware/blob/master/plat/rockchip/rk3588/drivers/soc/soc.c
原理图：https://dl.dragonwake.com/download/LubanCat4/2-hardware/LubanCat4_SCH_20240221.pdf

### -10 软件复位实机结果

用户通过 UART 执行 reboot，CRU_GLB_RST_CON 0→0x0c；PMU1GRF_SOC_CON1 0→0xffff，PMU1SGRF_SOC_CON0 0x18→0x1f，PMU1GRF_SOC_CON7 0→0x3000，PMU1SGRF_SOC_CON14 0→0x20，PMU0IOC 0x20 保持。全部读回通过。随后 CODE471 cold pass / dsu pass，四通道训练通过，容量0x100000000，reference policy pass；flashboot CODE472 CRC32 PASS，-10 从 eMMC 启动，HS200/ADMA2 自检、MST23、USB HS 480Mbps 枚举、RockUSB ready 均通过。与 -09 仅 CRU/PMU 联动仍 not cold map 的结果形成对照。确认这一轮 UART 软件复位及重启成功；尚未确认连续多次复位、USB 主机 reboot 及 VMware 重新接管稳定性，不把单次成功视为全面验证。建议先运行 info，再执行主机 reboot 并重复确认版本、冷态及 info，失败时保留硬件 RESET/MaskROM 恢复路径。未改动固件。

用户随后确认主机端 rkboot reboot 也可用。UART 和 USB 主机发起的软件复位均有成功实测反馈；连续复位次数及独立读写压力测试未提供。日常可用 update-loader 成功后执行 rkboot reboot，重枚举后运行 info 验证；保留 RESET 与 MaskROM 恢复路径。

## MMU 第一阶段（daily-20261203-11）

UART `cpu` / `mmu status` 只读显示 EL、MIDR、MPIDR、SCTLR、CTR、MMFR0、TCR、MAIR、TTBR0 和 DCache 最小行大小。不改变系统寄存器。旧 verify_cache.h 仅映射低1GiB，不适合当前 IRAM 入口。新增 mmu_layout.c 与 loader_mmu_layout.h 作为主机离线 EL3 identity-map 模型，低1GiB DDR Normal NC、0xf0000000..高地址 MMIO Device/XN（SRAM 1MiB单独4KiB页 Normal NC；其所在2MiB块剩余1MiB不映射）。其余 DDR 不映射，不是最终系统页表；RAM暂未细分执行/只读权限。保留 Attr2 WBWA 但不使用。模型不链接入当前固件，不分配实机页表、不启用MMU/DCache；0x07000000仅为测试示例。未来先核实物理范围、权限、EL3异常向量、DMA和缓存维护，再启用。主机 loader_mmu_model 测试覆盖描述符、RAM/MMIO属性、IRAM与未映射地址。尚未编译或实机验证-11。继续使用已验证的 reboot 路径。

## MMU 第二阶段（daily-20261203-12）

-11 用户实测启动及 cpu 命令正常：EL3、MIDR 0x412fd050、MPIDR 0x81000000、SCTLR 0xc52838，M/C/I 均0，CTR 0x84448004，DCache 最小行64B，MMFR0 0x101122。原 TCR/TTBR/MAIR 在 MMU 关闭时不代表有效映射。

新增手动 mmu test，保留默认 M=C=0。固定低DDR 0x07000000..0x07003fff 页表、0x07004000测试页，避开现有 Loader/DMA/app 固定区；可信应用运行后拒绝测试。预检 EL3、DAIF、SPSEL、M/C/I/WXN/EE；USB 空闲、无固件上传/显示/应用/复位挂起。临时向量2KiB对齐，汇编短时启用 M，DCache 不启用，不访问真实 MMIO，通过 AT S1E3R 查询 DDR/UART/未映射地址，测试保留页 CPU 读写；退出恢复 SCTLR、TCR、MAIR、TTBR、VBAR、PAR。同步异常在向量仍可达时尝试恢复；若映射错误导致向量不可达可能挂起，需硬件 RESET。此版无全局 MMU/DCache、无 eMMC 写入；尚未编译或实机测试。先通过 CTest 和启动，再在空闲串口执行 mmu test，之后 cpu 与 rkboot info 确认恢复。页表仅覆盖低1GiB及实验 MMIO/SRAM 区，不是最终系统内存图。

## 局部 DCache 实验（daily-20261203-13）

-12 实测 mmu test PASS：PAR DDR 0x4400000007004900、UART 0xfeb50900、未映射0x80b，SCTLR 恢复0xc52838。-13 增加 cache test：保留 0x07200000..0x073fffff 专用2MiB block，实际只触碰首4KiB，分别用 NC 与 WBWA 映射执行16遍8192个64位读取，计时并校验累加、PAR属性及写回。仅 WB 阶段开启 C，进入前逐64B invalidate，退出前逐64B clean+invalidate；页表、代码、栈及 USB/eMMC DMA 仍 NC。WB 同步异常不尝试不安全的脏缓存恢复，需硬件RESET。测试前禁止运行过可信应用、USB忙、显示、上传等状态；仅验证CPU局部缓存，不是DMA一致性或系统吞吐基准。默认启动不启用MMU/DCache，原 mmu test 保留。尚未编译或实机验证-13，需关注64KiB镜像限制。

## DCache 实验诊断修正（daily-20261203-14）

-13 用户实测 NC 40424 ticks（约1684.33us），WB 1352 ticks（约56.33us），局部读取耗时比约29.9；两个 PAR 都是0x4400000007200900，SCTLR 恢复0xc52838，ESR/FAR=0，测试 FAIL。原代码两阶段都在 C=0 时执行 AT，PAR 可反映实际有效属性而非页表原始配置；因此旧 WB PAR=0x44 不能证明 WB 页表错误，也不能直接宣布完整测试通过。-14 保留开启前 PAR，增加实际 C 状态下的 SCTLR 与 PAR，输出页表描述符、累加值和写回结果；校验 active PAR、M/C 位、原描述符属性、地址、累加与写回，未放宽 PASS 判定。保留相同测试区、计时循环和 cache 维护流程。参考 Arm SCTLR_EL3.C 与 PAR_EL1.ATTR 定义。尚未编译/实机验证 -14；若 active PAR 仍不同，记录原值再分析，不忽略数据一致性问题。默认 MMU/DCache OFF 不变。

## eMMC DMA 局部 Cache 只读实验（daily-20261203-15）

-14 用户实测 cache test PASS：NC 40392 ticks、WB 1352 ticks，active PAR 0x44/0xff，SCTLR 0xc52839/0xc5283d，恢复0xc52838，累加8192和写回正确；读取耗时比29.87，仅限4KiB重复读取。-15 新增手动 cache emmc，只读 LBA0..127，不写 eMMC。独立 5页页表 0x07008000..0x0700cfff、fail-stop 向量0x0700d000；仅 0x02130000 和 0x02150000 两个64KiB缓冲页在CPU独占作用域 WBWA，DMA/描述符/哨兵/其它RAM仍NC。DMA始终M=C=0。测试普通verify_batch基线、缓存取反全量RAM写回、实际ADMA回读、缓存和NC全量比较、首/中/尾错误注入；缓存作用域包括维护与切换开销。两种fill计时边界不同（NC包含描述符/尾部准备），不可直接作为严格加速比；compare计时可作为近似对比。失败禁用存储直至重启；异常fail-stop需硬件RESET。正常写入/自更新仍旧路径，EMMC_WL_CACHE_VERIFY保持OFF。本轮尚未编译、实机或测量64KiB镜像余量；先通过构建/CTest，再测试cache emmc及info。不要并发主机请求。

## CODE472 迁移到 DDR（ddr-20261203-01）

-15 旧 IRAM 构建超过64KiB，链接保护正确拒绝；用户随后误用旧 bin 更新，不能视为新构建成功。新 `ddr`/`ddr-single` 独立预设；保留旧 `daily`/`single` 和原板级启动槽作为救援，不直接更改 eMMC。DDR image 0x03001000..0x03feffff，BSS 不越0x04000000，栈至0x04010000，暂存0x05000000、应用0x06000000。镜像上界取运行区、暂存区、介质槽边界最小值，由 CMake 解析共享头并由链接器/设备/主机共同校验；当前为0xfef000字节，非独立写死1MiB或64KiB。LBA2048..65535 仅为实验布局上界，不代表实卡未分区或可覆盖；扩展前必须核实真实分区、备份所涉全部扇区。USB上传仍512B分块，ADMA仍64KiB分块，头最后提交，主机独立分块读回。D7 UPD2分别报告上传能力和持久启动能力，只有新版CODE471真实eMMC handoff cookie 才允许扩大持久更新；MaskROM单镜像、热跳和旧引导默认64KiB。单镜像仍物理受SRAM容量约束（CODE471 128KiB之后最多384KiB含RLB1），不能当作完整大镜像通用运输。

第一阶段只执行 `cmake --preset ddr-single && cmake --build --preset ddr-single -j`，进入MaskROM，`sudo build/preset-ddr-single/host/rkboot/rkboot boot build/preset-ddr-single/bin/loader.bin`。核对 DDR resident / entry 0x03001000、USB/ADMA、mmu test、cache test、cache emmc、info。不得用旧 update-loader 安装大于64KiB的镜像；持久升级须后续备份并验证 CODE471 IDB 和RLB1，使用已知可写指定启动区的救援工具。尚未交叉编译/实机验证、未对实卡分区做确认；新主机 --expand-slot 仅是明确确认，不自动判断分区安全。保留旧文件并且构建失败不继续烧录。

## DDR 常驻实机通过及永久迁移预检

用户 MaskROM 启动 ddr-single-20261203-01：CODE471 冷态和四通道 DDR 训练通过；SRAM 内嵌 RLB1 与 DDR staging CRC32 PASS；CODE472 entry 0x03001000，DDR resident / DDR USB DMA，上传容量16707584B，持久启动容量仍65536B（无新 eMMC handoff cookie）。HS200/ADMA2、MST23、USB480Mbps 枚举及 RockUSB ready；mmu test PASS；cache test PASS（40423/1353 ticks）；cache emmc PASS（NC fill+descriptor 33728 ticks，WB fill+scope12928；NC compare48849，WB compare+scope13839）。后者含切换/维护开销，填充边界略不同；正常写路径未启用 Cache。尚未验证 DDR resident 的持久启动、大镜像上传/自更新、实际写入吞吐、主机 CTest。

永久迁移先构建 `ddr`，从当前 RAM Loader 只读备份 LBA0 起65536扇区，使用 `tools/check-ddr-migration.py` 核验新旧 RKNS/RLB1 与扩展区。此脚本不写盘，发现 MBR 分区项/GPT 或非空扩展区即拒绝；备份必须保留。完成预检后才讨论使用已验证的旧 MaskROM writer 写 LBA64 与2048；不使用当前 scratch-only Loader 执行通用写，且无断电原子性。尚未确认实卡备份、分区布局或新永久镜像编译。
