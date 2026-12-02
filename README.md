# RK3588 裸机开发

面向 Rockchip RK3588/RK3588S 的独立裸机系统与 Bootloader。

## 开发路线

- MaskROM 与 USB 下载
- SRAM 程序执行
- ARM64 启动
- UART 与时钟
- DDR 初始化
- 异常级别
- MMU 与 Cache
- GICv3 与定时器
- SMP 多核
- 内核与 Shell
- 外设驱动

## 当前进展

自研 DDR1848 初始化已在当前 RK3588S 板卡上通过 DDR 读写、C 程序执行、BootROM 交接及原厂 USBPlug 集成测试。详见 [DDR1848 实机验证记录](boot/ddr1848/README.md)。

## MIPI-DSI 显示驱动

原 [RK3588_MIPI_BareMetal](https://github.com/rstg00po54/RK3588_MIPI_BareMetal/tree/84a8f6596c59dbe2e087ee52a3c35c1ec07f82aa) 的完整文件快照已导入 [drivers/display/mipi](drivers/display/mipi)，保留原目录、源码、测试、诊断程序与文档。

- `make mipi-build`：交叉编译 MIPI C 驱动对象。
- `make mipi-test`：运行 MIPI 主机单元测试。
- `make mipi-c-draw`：编译第45阶段 CODE472 绘图诊断（尚待目标编译与实机复验）。
- `make mipi-clean`：清理 MIPI 模块构建产物。

当前为仓库级整合；MIPI 原有打包脚本仍使用原厂 DDR，不代表自研 DDR + MIPI 联合启动已验证。后续须验证 CODE471/CODE472 交接、显存和栈地址、板级电源与时钟配置。诊断镜像仅限 RAM 执行，不得用于 Flash 写入。

详见 [整合说明](docs/ddr-mipi-integration.md)。

## 工程目录与常用命令

- `boot/ddr1848/`：当前自研 DDR 驱动，正式代码在 `core/`、`vendor/`、`physical/`。
- `boot/ddr1848/tests/`：DDR 单元测试和原始对照夹具。
- `boot/ddr_cold/`、`boot/sram/`、`boot/sram_app/`、`boot/legacy/`：历史实验和可复用的 SRAM/USB 开发代码，暂不删除。
- `drivers/display/mipi/`：MIPI 显示模块。
- `reference/rkbin/`：必要的原厂固件及打包工具。
- `docs/`：技术记录。

```sh
make ddr1848       # 自研 DDR RAM-only 构建
make ddr1848-handoff
make ddr1848-usbplug
make mipi-build
make mipi-test
```

原始完整工作树（包括 U-Boot/Linux 参考源码）保存在 [归档分支](https://github.com/rstg00po54/RK3588_BareMetal/tree/archive/pre-cleanup-20261202)。详见 [工程整理说明](docs/repository-layout.md)。

早期 v02–v09 实验已集中到 [boot/legacy](boot/legacy)，不属于正式 DDR1848 构建。历史版本可用 `make legacy-build LEGACY_VERSION=v06` 或 `make legacy-pack LEGACY_VERSION=v06` 单独编译或打包。
