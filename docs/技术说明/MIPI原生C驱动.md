# MIPI 原生 C 驱动

`src/apps/ddr/mipi.c` 为 DAP1 演示应用，负责图案与验证。`src/drivers/display/mipi/runtime/ebf410125.c` 为独立板级显示会话，包含 PMU、GPIO、DCPHY、DSI Host、面板指令、VP2 视频、eSmart0 显存和清理。`src/fb_draw.c` 为不依赖硬件的绘图实现。保留 GPLL/6 99MHz SYS 和 66MHz DCLK 等实测板级配置。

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

## 第二阶段：常驻显示实验

第一阶段使用者确认画面与旧版一致。新增 `LOADER_DISPLAY=ON`，把同一个 EBF410125 驱动链接进 CODE472，保持会话状态在 Loader BSS。首次实验只允许只读 eMMC，避免并发显示 DMA 与写擦未经验证；默认关闭，不影响原 Flash 配置。显示初始化命令使用 RockUSB 私有 0xdd，D7 快照保留 ABI 版本并在偏移88/92处新增 DSP1/状态。`display on` 黑底并保留原6秒检测，`display off` 完整清理，仍要求冷启动后才能再次开启。只要 MIPI 初始化已尝试（包括旧演示），禁止 D3 Loader 热跳转，避免绕过冷态保护或丢失 DMA 状态；普通应用热上传不受影响。ABI1 尾部新增可选显存获取和刷新回调，纯绘图 `display_demo.bin` 使用普通应用槽，替换 hello；连续运行切换图案，不操作控制器。旧 mipi.bin 仍保留一次性测试方式。尚未编译或上板，64KiB CODE472 限制仍由构建检查，USB/只读 eMMC 与 VOP 并行工作需实测。若错误，关闭显示或断电，禁止反复初始化。

```sh
cmake -S . -B build/display -DLOADER_DISPLAY=ON -DEMMC_SPEED_TEST=2 -DEMMC_MULTI_READ=ON -DEMMC_ADMA2=ON -DEMMC_ADMA_FAST=ON -DEMMC_HS200=ON
cmake --build build/display -j
cmake --build build/rkboot -j
# 断电进入 MaskROM 后：
sudo build/rkboot/rkboot boot build/display/bin/code471.bin build/display/bin/code472.bin
sudo build/rkboot/rkboot shell display on
sudo build/rkboot/rkboot app build/display/bin/display_demo.bin --run
sudo build/rkboot/rkboot shell run app
sudo build/rkboot/rkboot shell display status
sudo build/rkboot/rkboot info
sudo build/rkboot/rkboot shell display off
```
