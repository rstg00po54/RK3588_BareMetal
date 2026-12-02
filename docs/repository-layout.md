# 工程目录与维护边界

## 正式启动链

以 2026-12-02 实测无返回基线 `d0d4368` 为准。CMake 为唯一推荐的正式构建入口；使用 `-DDDR_NO_RETURN=ON` 选择当前实测启动方案。普通 CMake 构建保留 BootROM 返回路径，以便回退。

| 目录 | 职责 |
|---|---|
| boot/ddr1848/core、vendor、physical、sram_probe | DDR、训练、地址映射、SRAM 入口 |
| drivers/usb | 当前 DWC3 EP0 接管及常驻 RockUSB |
| boot/loader | CODE472 入口、链接脚本、eMMC 包装、Shell |
| include | 跨模块应用 ABI |
| apps/ddr | 独立 DDR 应用 |
| drivers/storage/emmc | eMMC 驱动与模型测试 |
| drivers/display/mipi | 显示驱动与独立诊断 |
| archive/usb | 已被常驻 Loader 替代的早期 USB 源码 |
| tools | 主机工具与兼容构建、逆向验证脚本 |
| boot/ddr1848/tests、audit | DDR 回归与原厂对照 |
| reference/rkbin | 原厂参考文件，不属于自研运行时 |

## 维护规则

正式 USB 源码不再放在 DDR 驱动目录下。旧 USB 诊断源码保留且构建脚本已更新路径，不参与 CMake 默认构建。公共 ABI 只保留一份。DDR 核心、Vendor、测试和审计暂不拆散，避免改变经过板卡验证的紧耦合路径；V5 参数生成与 Native 仍以可选配置保留。

构建目录使用 build/ 或 build-*，不提交构建产物。文件搬迁不改变硬件寄存器、训练、存储或 USB 算法；仍需要在目标工具链上重新编译，确认 CODE471 不超过 65536 字节并做实机回归。历史技术文档中的路径和阶段名称可能指向当时的版本，按 Git 历史查阅。

正式命令见根目录 README。旧 Makefile 和脚本用于历史验证，不作为新功能入口。
