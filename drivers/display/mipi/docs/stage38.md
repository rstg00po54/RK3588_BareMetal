# 第38阶段：DDR Framebuffer 首次 DMA 输出

第37阶段实机确认横向彩条、纯红、纯绿全屏正常；竖向硬件彩条仅右半屏。实测帧周期 0x40cb 微秒（16587微秒），约60.29Hz。保留原时序，不再改动彩条生成器。

新增 code472-fb 目标：冷态 MaskROM 专用，假定物理地址 0x10000000 至 0x107e8fff 未被其他组件占用（不是通用内存分配器）。EL3 MMU 必须关闭，VOP 两个 MMU 必须处于0x18，eSmart0 四区域必须关闭。CPU 生成 1080x1920 ARGB8888 四色象限（左上红、右上绿、左下蓝、右下白），stride=4320 bytes，清缓存到一致性点；单层 eSmart0 region0 接 VP2，DMA 使能后 GPIO 背光保持6秒，检查 DSI IRQ 和 MMU fault/stall，结束禁用region并关背光。参考 Rockchip U-Boot rockchip_vop2.c 的 eSmart0 窗口定义与已有 src/esmart0.c 规划。未验证 DMA 实际输出和内存区域的独立占用情况，未进行 GCC 编译；仅用于当前专用测试板冷启动。不写 Flash、不改 DDR 工程。PWM 调光与 DSI 退出命令模式超时仍待解决。
