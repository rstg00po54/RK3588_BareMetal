# 528 MHz 后期状态比较与独立 CE24 诊断

板卡采集 20261130-060354（原厂 FSP1）及 20261130-060817（独立 FSP0）各 526 个 BUS 地址：504 个共同 MMIO 地址，388 相同、116 不同；六个共同 DDR 地址在原厂返回 FFFFFFFF、独立返回 ABORT。每日志 16 个 Bank 相对地址在地址上不同。两次均无 DDR 模式测试。

GitHub Blob 8d5e55ebf63d94618b448b79757b1f07733fd076 在 ce24..cecc 与 cf38..cfe4 的实际 LLVM AArch64 反汇编解析十次 CRU 写入及每活动通道两次写入。cf38 确定 H+88=FD7C0000、H+8+ch*20 为 PHY、H+c8/d0 为 DDR GRF。ce24 使用 H+d8..e4 通道 ID，跳过 15。测试板四通道。
预测的 CRU、PHY+18 bit12 及 GRF+1c 低半字节结果与实测差异吻合。这是外部异常原因的假设，而非因果证据。原厂在 b92c 调 ce24，但完整前置上下文与依赖尚未重建。

post528_late 是有意独立的可选实验，在独立映射成功发布及基线异常后执行。仅接受精确实测前状态（含 F0、四通道、控制器/DFI/端口状态），写前检查全部输入，重放原厂十次 CRU 高字写及八次逐通道写入，检查回读并在不匹配时停止。额外软件回读为诊断，非原厂顺序。无权限改变、DDR 写入、USB 重启或存储写入。同一实验不加入 GRF 延迟或其他候选。
原生独立模拟测试及 AArch64 目标文件编译本地通过。完整链接镜像、实际 MMIO 效果与芯片结果未测。模拟实现高字语义，不是真实 DDR 状态机。

主机测试：
    cc -std=c11 -O2 -Wall -Wextra -Werror boot/ddr_cold/post528_late.c boot/ddr_cold/test_post528_late.c -o /tmp/test-post528-late
    /tmp/test-post528-late

完整审查/构建后才使用现有已审查冷启动签名、全新物理 POR、纯 SRAM Monitor、timerinit、usbstart 及仅 RAM 的 sram-usb run。在 DDR528_COLD_SIGNATURE 与 DDR528_MR14_DIAG 之外选择启用 DDR528_LATE_DIAG。进入辅助函数前基线 BUS 快照必须显示异常。报告完整 UART 日志。即使同步异常恢复，总线访问仍可能挂起。不得部分状态重试，不得写 Flash。
