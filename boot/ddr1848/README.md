# DDR1848 实机初始化

## 已验证的板卡基线

RK3588S，LPDDR4X，四个 16 位单 Rank 通道，容量识别为 4 GiB，目标 F0 频率为 1848 MHz。以下为 2026 年 12 月 1 日板卡实测结果。

- V5：在 32 MiB 至 3.5 GiB 地址范围内选取 112 个互不重叠的 4 KiB 页，三轮读写测试通过，DDR 取指及运行栈测试通过。
- V6：独立 GCC 编译、链接的 C 程序运行成功，已初始化数据、BSS 清零及 DDR 栈验证通过。
- BootROM 交接：自研 DDR CODE471 返回 BootROM 后成功执行 CODE472 参考探测程序，26 个防火墙及地址映射寄存器与原厂 DDR 对照结果一致。
- 混合集成镜像（提交 `761c12ef4780d991d98fb7c32038e1ca807bacb9`）：CODE471 裸镜像大小为 65168 字节；原厂 USBPlug v1.11 的 RCI、RFI、RCB 返回结果与纯原厂方案一致。RFI 识别三星 eMMC，共 61472768 个扇区；RCB 返回 `3F 07 00 00 00 00 00 00`。

以上结论仅适用于当前实测板卡，不代表全容量内存测试、频率独立测量、长期稳定性、其他板卡兼容性、安全策略或存储写入验证已经完成。当前通过集成测试的 USBPlug 仍是原厂二进制程序。

## 编译

在仓库根目录执行，需要 GNU AArch64 交叉编译工具链及 `reference/rkbin` 中现有的打包工具。

```bash
sh tools/build-ddr1848-physical.sh
sh tools/build-ddr1848-handoff.sh
sh tools/build-ddr1848-vendor-usbplug.sh
```

正式初始化源码分为 `core/`（核心）和 `vendor/`（原厂逻辑的独立 C 重建），不依赖外部 V36 压缩包。

- `physical/`：实机入口、访问接口和链接脚本。
- `sram_probe/`：SRAM 诊断及共用启动汇编。
- `tests/`：独立测试，`tests/fixtures/` 保存原始反汇编与机器码夹具。
- `audit/`：离线模型与链接审计。

正式构建仍按原来的核心源码、原厂逻辑重建源码顺序编译；仅调整目录与 include 路径。

## 测试说明

每次 RAM-only 下载测试前断电并重新进入 MaskROM，仅使用 `rkdeveloptool db`，不要将诊断镜像写入 Flash。

默认诊断版本在停机前恢复 DSU 冷启动配置；专门的 BootROM 返回版本在核对寄存器值后保留与当前板卡原厂 DDR 实测一致的配置。

## 下一阶段

开发运行于 DDR 中的自研 CODE472 USB 监控程序，尽量复用此前的 SRAM USB 驱动，使应用下载、执行及返回期间保持 USB 连接。目前尚未验证不复位 MaskROM USB 控制器的直接接管方案。
