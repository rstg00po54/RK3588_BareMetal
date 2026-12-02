# 工程目录与维护边界

## 正式启动链

以 2026-12-02 实测无返回基线 `d0d4368` 为准；第一轮目录整理 `7404cb2` 也已通过编译、冷启动与读取回归。CMake 为唯一推荐的正式构建入口，默认无 BootROM 返回。使用 `-DDDR_NO_RETURN=OFF` 选择兼容启动路径。

| 目录 | 职责 |
|---|---|
| drivers/ddr/core、vendor、physical | DDR、训练、地址映射、物理访问 |
| boot/startup | SRAM 启动入口、CODE471 启动流程与链接脚本 |
| drivers/ddr/sram_probe | 历史 SRAM 探测程序 |
| drivers/usb | 当前 DWC3 EP0 接管及常驻 RockUSB |
| boot/loader | CODE472 入口、链接脚本、eMMC 包装、Shell |
| include | 跨模块应用 ABI |
| apps/ddr | 独立 DDR 应用 |
| drivers/storage/emmc | eMMC 驱动与模型测试 |
| drivers/display/mipi | 显示驱动与独立诊断 |
| archive/usb | 已被常驻 Loader 替代的早期 USB 源码 |
| tools | 正式主机工具与构建辅助 |
| archive/build | 旧构建及兼容脚本 |
| archive/reverse | 离线原厂逻辑对照、逆向工具 |
| drivers/ddr/tests、audit | DDR 回归与原厂对照 |
| reference/rkbin | 原厂参考文件，不属于自研运行时 |

## 维护规则

正式 USB 源码不再放在 DDR 驱动目录下。旧 USB 诊断源码保留且构建脚本已更新路径，不参与 CMake 默认构建。公共 ABI 只保留一份。DDR 核心、Vendor、测试和审计整体迁入 `drivers/ddr/`，相互路径不变。SRAM 启动代码单独迁入 `boot/startup/`；V5 参数生成与 Native 仍以可选配置保留。

构建目录使用 build/ 或 build-*，不提交构建产物。文件搬迁不改变硬件寄存器、训练、存储或 USB 算法；仍需要在目标工具链上重新编译，确认 CODE471 不超过 65536 字节并做实机回归。历史技术文档中的路径和阶段名称可能指向当时的版本，按 Git 历史查阅。

正式命令见根目录 README。旧 Makefile 和脚本用于历史验证，不作为新功能入口。

早期独立 SRAM Shell、SAP1 应用与旧 CODE472 scratch 测试已从主分支删除；相关历史文档保留。独立 SRAM 探测、原厂寄存器对照和指令夹具仍用于回归。MIPI C 版经板卡使用者确认正常，正式 `mipi.bin` 仅使用 C 逻辑及公共 DAP1 汇编入口。旧 `diag/` 已删除；历史独立诊断按 `5ba481b` 查阅。原厂 DDR 对照汇编及测试夹具仍保留。
