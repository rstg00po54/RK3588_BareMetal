# MIPI 原生 C 驱动

`apps/ddr/mipi.c` 为 DAP1 演示应用，负责图案与验证。`drivers/display/mipi/runtime/ebf410125.c` 为独立板级显示会话，包含 PMU、GPIO、DCPHY、DSI Host、面板指令、VP2 视频、eSmart0 显存和清理。`src/fb_draw.c` 为不依赖硬件的绘图实现。保留 GPLL/6 99MHz SYS 和 66MHz DCLK 等实测板级配置。

板卡使用者已确认 C 版实机好用。正式 CMake 仅生成 `mipi.bin`，旧 `mipi-c.bin` 名称不再生成。旧汇编及专用诊断构建已删除；完整历史见提交 `5ba481b`。未移植旧汇编全部可选诊断模式，仍仅适用于 EBF410125 冷启动后一次运行，不写存储，不支持通用显示设备或未经验证的重复初始化。

```sh
cmake -S . -B build/mipi
cmake --build build/mipi --target mipi-app -j
# 确保 Loader 已在本次冷启动中运行，且未尝试 MIPI
sudo build/rkboot/rkboot mipi build/mipi/bin/mipi.bin --run
```

使用 rkboot 上传并执行，观察屏幕、串口及返回状态。失败须断电恢复，不强制再次运行。旧构建目录可能残留已删除目标的二进制，建议使用新目录。

## 第一阶段：显示驱动与绘图分离

`display_session.h` 定义零初始化的调用者会话；`display_init` → `display_get_surface` → 上层绘图 → `display_flush` → `display_enable` → `display_monitor` → `display_shutdown`。底层不调用绘图函数、不引用 DAP1 API；演示不访问控制器寄存器。保留原 VOP/DSI/DCPHY/面板/背光配置、显存 0x10000000..0x107fffff、缓存同步与清理顺序，原图案和 120×50ms 监测时长不变。DAP1 ABI1 仍无 BSS/数据重定位，状态在调用者栈上。当前仍为一次性冷态会话，尚未迁移至常驻 Loader，不支持跨应用持续扫描、双缓冲或重复初始化。本次仅改源代码并待编译和实机回归；独立旧 MIPI 模型测试入口保留。
