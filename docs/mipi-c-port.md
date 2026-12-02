# MIPI 原生 C 移植候选

`apps/ddr/mipi.c` 使用 DAP1 通用入口及现有 C 绘图函数、板级屏幕数据。将原汇编正式使用的冷启动流程改写为 C：PMU、GPIO、DCPHY、DSI Host、面板指令、VP2 视频、eSmart0 显存和清理。保留 GPLL/6 99MHz SYS 和 66MHz DCLK 等原板级配置，不使用尚未适配这组时钟的通用计划器。未迁移旧汇编的全部可选诊断模式。仅支持 EBF410125 冷启动一次测试；不修改存储。

默认 CMake 同时生成 `mipi.bin`（汇编实测基线）和 `mipi-c.bin`（C 候选）。断电重新启动 Loader 后，执行 `sudo python3 tools/ddr-app.py build/bin/mipi-c.bin`，进入 Shell 运行 `run mipi`，观察屏幕、串口及清理结果；不能在同一次冷启动重复测试 MIPI。新 C 版未经实机验证，若失败应断电，不强制重新运行。旧汇编待新版本实际通过后再移除。
