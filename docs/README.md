# 技术文档索引

## 当前开发入口

- [根目录 README：构建、下载和实测基线](../README.md)
- [工程维护边界](repository-layout.md)
- [DDR 实机记录](../drivers/ddr/README.md)
- [常驻 Loader v11](ddr-resident-v11.md)
- [MIPI 原生 C 驱动](mipi-c-port.md)
- [MIPI 历史整合](ddr-mipi-integration.md)

## 历史技术记录

本目录其余 DDR、SRAM、USBPlug、eMMC 文档为逆向过程及阶段性实机记录，保留原始上下文；不作为当前构建命令依据。旧 `boot/ddr1848/` 路径现对应 `drivers/ddr/`，旧启动入口与链接脚本移至 `boot/startup/`，旧构建和逆向脚本移至 `archive/build/` 与 `archive/reverse/`。历史记录不等同于当前驱动状态。
