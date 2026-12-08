# DDR1848 实机初始化

## 最新基线：无 BootROM 返回

2026-12-02 实测：V4 DDR + 自研 EP0 USB 接管 + 常驻 Loader v11.1。CODE471 为 64904 字节；4 GiB、四通道训练、CRC32 上传 CODE472、eMMC 8 bit SDR、RockUSB 枚举均通过。LBA 0 起 1024 扇区读取与参考数据 SHA256 一致。这是历史基线，不是当前构建命令。当前统一 Loader 的构建和 RAM 启动见根目录 README。以下为历史 DDR 测试记录。

## 已验证的板卡基线

RK3588S，LPDDR4X，四个 16 位单 Rank 通道，容量识别为 4 GiB，目标 F0 频率为 1848 MHz。以下为 2026 年 12 月 1 日板卡实测结果。

- V5：在 32 MiB 至 3.5 GiB 地址范围内选取 112 个互不重叠的 4 KiB 页，三轮读写测试通过，DDR 取指及运行栈测试通过。
- V6：独立 GCC 编译、链接的 C 程序运行成功，已初始化数据、BSS 清零及 DDR 栈验证通过。
- BootROM 交接：自研 DDR CODE471 返回 BootROM 后成功执行 CODE472 参考探测程序，26 个防火墙及地址映射寄存器与原厂 DDR 对照结果一致。
- 混合集成镜像（提交 `761c12ef4780d991d98fb7c32038e1ca807bacb9`）：CODE471 裸镜像大小为 65168 字节；原厂 USBPlug v1.11 的 RCI、RFI、RCB 返回结果与纯原厂方案一致。RFI 识别三星 eMMC，共 61472768 个扇区；RCB 返回 `3F 07 00 00 00 00 00 00`。

以上结论仅适用于当前实测板卡，不代表全容量内存测试、频率独立测量、长期稳定性、其他板卡兼容性、安全策略或存储写入验证已经完成。该历史阶段使用原厂 USBPlug；已由上述自研 USB 基线覆盖。

## 历史编译（仅在旧 worktree 复现）

当前构建使用根目录 CMake。以下旧脚本已移出当前分支，先按 [归档索引](../../../archive/build/README.md) 检出对应历史版本。

在仓库根目录执行，需要 GNU AArch64 交叉编译工具链及 `reference/rkbin` 中现有的打包工具。

```bash
sh archive/build/build-ddr1848-physical.sh
sh archive/build/build-ddr1848-handoff.sh
sh archive/build/build-ddr1848-vendor-usbplug.sh
```

正式初始化源码分为 `core/`（核心）和 `vendor/`（原厂逻辑的独立 C 重建），不依赖外部 V36 压缩包。

- `physical/`：物理访问、工作区辅助及测试。SRAM 正式入口、启动流程与链接脚本位于`src/loader/`。
- `sram_probe/`：历史 SRAM 诊断，复用 `src/loader/entry.S`。
- `tests/`：独立测试，`tests/fixtures/` 保存原始反汇编与机器码夹具。
- `audit/`：离线模型与链接审计。

核心源码按功能合并为 11 个 C 文件和一个内部头文件；参数表仍独立。保留原有函数、寄存器值和训练流程，不保证合并后编译器产生的二进制逐字节一致。`dfs.c` 集中保存未进入当前冷启动主线的辅助流程，待编译及实机回归后再决定是否移除。

| 核心文件 | 用途 |
|---|---|
| `ddr.c` | 工作区、第二阶段、最终配置与交接 |
| `native.c` | 原厂辅助函数的 C 调度与冷启动入口 |
| `channel.c` | 通道初始化和颗粒探测 |
| `controller.c` | 控制器配置与状态保存/恢复 |
| `phy.c` | PHY 及电气配置 |
| `clock.c` | PLL 和 DFI 时钟切换 |
| `timing.c` | 参数生成与时序 |
| `training.c` | 低频和高频训练 |
| `adjust.c` | 训练结果调整 |
| `map.c` | 容量计算与通道映射 |
| `dfs.c` | 独立 DFS 辅助、控制器模型与信息记录 |
| `internal.h` | 内部声明与类型 |

独立原厂对照工具仍可使用旧版外部 V36 源码；`vendor/` 的兼容包含路径暂保留以免破坏测试。

## 测试说明

每次 RAM-only 下载测试前断电并重新进入 MaskROM。历史打包镜像使用 `rkdeveloptool db`，无返回版使用 `tools/direct-boot.py`；不要将诊断镜像写入 Flash。

默认诊断版本在停机前恢复 DSU 冷启动配置；专门的 BootROM 返回版本在核对寄存器值后保留与当前板卡原厂 DDR 实测一致的配置。

## 下一阶段

维护当前实测基线，转向 eMMC、存储启动和上层系统。保留历史配置用于回归，不再继续 DDR 裁剪。
