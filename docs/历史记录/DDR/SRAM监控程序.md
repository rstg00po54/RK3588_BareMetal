# SRAM Monitor v0.6.0：可返回应用程序

> 历史记录：该独立 SRAM Monitor / Shell 及其配套构建与主机工具已从当前主分支删除。需要复现实验时使用旧基线 `0a1f212`；当前系统采用 DDR 常驻 Loader / DAP1 应用。

这是首次实机实验，不是具备隔离的操作系统/进程模型。现有完整 Monitor 更新（sram-usb run）仍为 API 2，仍会断开并重新枚举。新的 exec 使用相同的已验证上传协议，再以请求 0x59 调用镜像、0x5a 读取结果。exec 不应复位 USB 或创建新 USB 句柄。

内存布局：当前 Monitor 保留在原来的 64 KiB 槽（FF001000 或 FF011000）。另一槽用于一个应用程序，前 60 KiB 为最大镜像空间，最后 4 KiB 为栈。不使用额外 SRAM Bank、DDR 或存储。应用覆盖此前暂存的备用固件，不是持久化安装的程序。

ABI 1：小端 header 字 SAP1 (31504153), 1, 16, 0。入口偏移 16，位置无关 AArch64 AAPCS64 代码。x0 指向 struct sram_app_api；w0 返回无符号 32 位结果。仅使用可信、短时且可返回的应用。Monitor 提供 puts/ticks 回调。无自动 BSS 初始化、调度、权限隔离、中断驱动 USB 服务或异常恢复。不得更改 MMU/Cache/EL/中断屏蔽、USB、超出保留范围的栈或 Monitor 内存。长时间或故障应用可能阻塞 USB。普通返回码本身不能证明应用特定功能成功。

编译与测试：
    make -f boot/sram.mk
    make -f tools/sram-usb.mk
    sudo install -m 755 out/host/sram-usb /usr/local/bin/sram-usb
    sudo sram-usb run out/sram-shell/sram.bin
    make -f boot/sram-app.mk
    sudo sram-usb exec out/sram-app/app.bin
    sudo sram-usb exec out/sram-app/app.bin
    sudo sram-usb ping

预期 UART：[APP] call; USB remains running、hello、returned 12345678。
预期主机：APP RETURN PASS; result=0x12345678；Monitor 槽不变。
测量 exec 时间并通过 dmesg 验证无 USB 断开。执行确认不明确或返回失败后不要重发。初始 v0.6.0 hello 上传验证成功，但应用未返回。见下方 v0.6.1 结果。

## v0.6.1 实机验证

三个递进的汇编探测均在板卡编译并运行，Monitor 位于 Slot A（FF001000），应用入口 FF011010，应用栈顶 FF021000。运行时 ABI 回调地址在 Monitor 内：puts FF002058，ticks FF002700。用户实测：

| 镜像 | 字节数 | 返回值 | 上传 + 执行 + 返回 |
|---|---:|---|---:|
| probe0.bin | 36 | 12345678 | 5 ms |
| probe1.bin | 80 | 12345679 | 6 ms |
| probe2.bin | 92 | 1234567A | 6 ms |

所有 CRC32 验证通过；主机在同一 USB 句柄确认结果及 ping，Monitor 槽未改变。UART 确认回调输出 "[APP] Assembly callback PASS"。没有主动重启控制器。先前 hello 失败的确切根因仍未证明；v0.6.1 的运行时回调指针存储与怀疑的绝对地址模板问题一致。下一步重新编译并测试 C hello。

重复出现不支持的 setup 80 06 0F00 0000 0005 是 GET_DESCRIPTOR(BOS)，不是应用执行错误。USB bcdUSB 为 0200，未声明 BOS 描述符。暂时保留当前 STALL 行为；日志限速已启用。不要伪造 SuperSpeed 或 LPM 能力。

Monitor Slot B 执行及普通 C hello 尚未使用 v0.6.1 测试。这些探测没有执行 DDR 写入。
