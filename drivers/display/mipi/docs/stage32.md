# 第32阶段：首次点亮硬件彩条

第31阶段实测 CFG_DONE 在 standby 释放后清零，VP2 时序读回通过、DSI VIDEO_MODE=3、两次行扫描标志通过，DSI 中断状态为0。结束时切换回命令模式超时（状态仍为3），故本阶段依照原厂 dw_mipi_dsi2_disable 在 standby 后将 IPI_PIX_PKT_CFG 清零再请求命令模式，并打印失败状态。

新增 `code472-colorbar`，复用第31阶段所有检查后才打开背光。按板级 PWM0 M2（GPIO1_A2 mux11），PMU PWM 时钟选择24MHz，PWM v3 period=600、duty=150、ctrl=0xb，正常极性、40kHz、25%占空比。检查 PWM0..3 未运行，避免修改正在使用的共享时钟。5秒期间每50ms检查 DSI IRQ 状态，异常提前关背光。结束恢复 GPIO1_A2 低电平、禁用 PWM、VP2 standby、清空 IPI 最大包、恢复命令模式、退出序列、关闭屏幕供电。读回失败时不继续发送命令。仅适用已经确认的 LubanCat-4IO DSI0 EBF410125，屏幕无需拔线；使用原厂DDR，不启动显存DMA，不写Flash。此前已实测视频链路，但可见画面未确认。本阶段新增代码尚未交叉编译或实机验证。
