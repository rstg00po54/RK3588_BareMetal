# 第44阶段：DSI 视频退出顺序

第43阶段实机确认 GPIO全亮、PWM 25%变暗、75%变亮、最终熄灭。计数器读零并不代表无输出，旧版误判导致不复用引脚。40kHz为名义值，未示波器实测频率。

第44阶段 code472-stop 复用第43阶段的显示和PWM流程，不使用DDR显存，不改防火墙。参考野火内核 dw-mipi-dsi2-rockchip.c 的 dw_mipi_dsi2_encoder_atomic_disable 与 dw_mipi_dsi2_disable，视频模式下保持VP2扫描，清IPI最大像素包配置，发命令模式请求，严格检查状态低三位等于2（不采用原厂的位与判定，避免把3误判为2）。切换成功后再停止VP2并走原有DCS退出序列；失败则停止VP2、断开接口，关闭Host/PHY及面板，不发错误模式下的DCS命令。未经过GCC编译和实机验证。
