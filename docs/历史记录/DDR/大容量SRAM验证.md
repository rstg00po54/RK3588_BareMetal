# 大 SRAM 启动实验

在原有实测 64KiB 代码 + 64KiB 状态布局之外，增加可选 DDR_LARGE_SRAM=ON。
本次先验证 MaskROM 直接下载，不写 eMMC，不返回 BootROM，不更改 DDR
训练寄存器或 CODE472 上限。布局（末端为不含地址）：

- 0xff000000..0xff001000：保留 4KiB。
- 0xff001000..0xff081000：512KiB 代码/只读数据。
- 0xff081000..0xff0c1000：256KiB BSS/工作区/向量/栈，其中栈64KiB。
- 0xff0c1000..0xff100000：保留252KiB，未探测实际权限。

链接器在至少128KiB镜像的末端放4个非零标记，启动时通过 UART 打印
SRAM LARGE IMAGE PROBE PASS，再执行原 DDR 初始化。此测试验证实际远端
上传内容和搬迁后的状态使用，不声称整个512KiB均已验证。C/Python直连
主机允许最大512KiB CODE471，CODE472、应用、热更新仍64KiB。
默认旧布局保持不变。若 ROM 拒绝大镜像或 UART 无输出，断电进入 MaskROM，
恢复原 build/flash 或 build/display 的64KiB CODE471；不写 Flash。
后续再接入 SRAM 精简 eMMC 读取驱动，实现不返回 ROM 的自启动。

实机回归：aff7f7f，用户 UART 确认 128KiB 镜像末端 0xff020ff0 校验通过，工作区 0xff081830，DDR 四通道 4GiB、自研 EP0、CODE472、HS200/ADMA2 全部通过。512KiB 最大镜像和全部状态区仍未逐段验证。
