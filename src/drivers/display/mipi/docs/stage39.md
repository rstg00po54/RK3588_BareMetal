# 第39阶段：显存图层路由修正

第38阶段实测 CPU 写显存、eSmart0 寄存器读回、Region0 使能均成功，DSI IRQ 和 MMU fault/stall 检查未发现异常，但用户报告没有可见图像，不能认定 DMA 输出成功。

第39阶段保留已验证的屏幕时序、GPIO 背光、显存地址与像素数据。依据野火内核 rockchip_drm_vop2.c 的图层唯一映射要求和 rockchip_vop2_reg.c 的 ovl_cfg_done_port 字段，指定 VP2 提交端口，设置八个互不重复的图层选择值 0x76543012（layer0=eSmart0），保留单层 VP2 路由。先显示横向彩条两秒作为光学基准，再显示四色象限六秒；新增图层配置前、DMA运行中和结束前的快照，含 VOP AXI 中断状态、VP2 raw 状态、eSmart0 地址/步长/尺寸等。AXI 状态可能受中断屏蔽影响，不能将零值等同于总线无错误。仍使用第38阶段假定未占用的 DDR 测试区，仅冷启动 MaskROM 实验；不写 Flash，不改 DDR 项目。PWM 和退出命令模式仍未解决。未经过 GCC 编译或实机验证。
