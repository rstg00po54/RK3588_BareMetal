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
