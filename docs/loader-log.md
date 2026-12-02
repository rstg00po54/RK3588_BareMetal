# Loader 串口日志

默认 INFO：只打印 eMMC 容量、经验证的实际工作模式与估算时钟、调谐轮数、数据自检、USB 速率、RockUSB 就绪和写入范围。普通 USB 枚举请求、正常热载进度、寄存器转储、成功 CSW 等移到 DEBUG；错误仍直接打印，结束时保留完整诊断。日志采用 ASCII，兼容常见串口终端。CODE471 DDR 初始化日志不变。

- `log debug`：运行时详细日志（仅后续事件，不能重放启动）。
- `log info`：恢复简洁输出。
- `log status`：显示当前日志等级。
- `status` / `emmc`：容量、模式、读写能力和窗口。
- `usb`：原始 USB 寄存器快照。
- `perf`：读取计时，以十进制字节与毫秒显示。
- `perf raw`：原始十六进制 tick，便于分析。
- `perf clear`：清除读取计数。

需要完整启动调试时，CMake 指定 `-DLOADER_VERBOSE_LOG=ON`，重新构建并热载。保持原有读写配置和访问限制。本次不修改数据传输算法、eMMC 初始化流程、DDR 或 Flash 内容。

启用标准 wl 时，`perf write` 显示成功写入请求的分阶段毫秒统计；`perf clear` 同时清除读、写统计。

`perf write` 进一步拆分读回校验阶段：缓冲区准备、DMA+状态、内存比较；开启 TUNED_VERIFY 时显示 EXT_CSD 检查复用次数。
