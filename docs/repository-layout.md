# 工程目录与维护边界

- `boot/ddr1848/`：正式 DDR 驱动，包含核心初始化与升频、原厂逻辑重建、实机入口、测试和审计。
- `boot/sram/`：SRAM Shell、USB Monitor、应用 ABI；用于后续自研 USBPlug。
- `boot/sram_app/`：通用应用示例、只读 DDR 探测。
- `drivers/display/mipi/`：MIPI 显示模块。
- `tools/`：编译、CODE471 打包、USB 主机工具及独立原厂逻辑验证。
- `reference/rkbin/`：必要原厂固件与打包工具。

已删除 v02–v09 独立历史工程与 DDR528 独立候选、专用测试、构建脚本及部分过时文档。通用裸机 memcpy/memset 移入 `boot/ddr1848/physical/memops.c`，CODE471 打包工具统一为 `tools/pack-code471.py`。早期启动与 USB 功能已由较新的 DDR1848 启动入口和 SRAM USB Monitor 覆盖。保留 DDR1848 正式源代码、MIPI 驱动、板卡基线和可独立运行的原厂对照工具；保留的技术文档中可能包含历史实验名称。

不更改 DDR1848 内部 528 MHz 初始化和升频逻辑。不新增归档或备份。所有诊断镜像仅限 RAM 下载。

## DDR 核心文件合并

`boot/ddr1848/core/` 由 68 个文件合并为 15 个文件：11 个 C 文件、`internal.h`、3 个参数表。合并不改训练算法及寄存器配置；同名私有函数仅为避免编译冲突而重命名。未经过实机回归的独立 DFS 辅助集中至 `dfs.c`，不在本次直接删除。原厂重建与对照测试暂保留原有拆分。
