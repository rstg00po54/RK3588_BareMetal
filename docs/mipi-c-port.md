# MIPI 原生 C 驱动

`apps/ddr/mipi.c` 使用 DAP1 通用入口及现有 C 绘图函数、板级屏幕数据。包含 PMU、GPIO、DCPHY、DSI Host、面板指令、VP2 视频、eSmart0 显存和清理。保留 GPLL/6 99MHz SYS 和 66MHz DCLK 等实测板级配置。

板卡使用者已确认 C 版实机好用。正式 CMake 仅生成 `mipi.bin`，旧 `mipi-c.bin` 名称不再生成。旧汇编及专用诊断构建已删除；完整历史见提交 `5ba481b`。未移植旧汇编全部可选诊断模式，仍仅适用于 EBF410125 冷启动后一次运行，不写存储，不支持通用显示设备或未经验证的重复初始化。

```sh
cmake -S . -B build/mipi
cmake --build build/mipi --target mipi-app -j
# 确保 Loader 已在本次冷启动中运行，且未尝试 MIPI
sudo python3 tools/ddr-app.py build/mipi/bin/mipi.bin
```

进入串口 Shell 执行 `run mipi`，观察屏幕、串口及返回状态。失败须断电恢复，不强制再次运行。旧构建目录可能残留已删除目标的二进制，建议使用新目录。
