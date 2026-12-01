# 独立 CODE471 SRAM 入口探测（阶段 0）

此前 cold_steps.c 主机测试：DDR cold steps mock PASS（用户 Ubuntu）。
本探测不调用 cold_steps.c，目的是在 DDR 初始化前证明 ROM 可以传输并执行独立第一阶段镜像。

原厂 DDR v1.18 配置位于文件偏移 0x115d0，选择字节 0x115da=13。所选字 0x11604=0x2016e360 编码 UART2、mux0、波特率 1500000。Pinmux 路径 0x650..0x674 写入 FD5F4000=0x0ff00880 和 FD5F800C=0x0ff00aa0。UART 路径 0xfff0..0x1006c 配置 LCR=0x83、DLL=1、LCR=3、偏移 0x98=1。探测程序在 DLAB 置位时显式清零 DLM。UART 时钟继承自 ROM，未独立配置；若无输出，不能据此认定 ROM 未进入 CODE471。

探测程序位置无关、不使用栈、小于 4 KiB，仅访问 UART pinmux/UART MMIO 及镜像自有的 256 字节暂存区。输出实际入口地址及 EL。即使 PASS 也有意永久停机。不写内存控制器、PLL 或存储，也不返回。禁止 Flash 命令。原厂 CODE472 和 FlashBoot 留在包中作为格式占位，若探测程序到达预定停机则不会执行。

编译：
```sh
make -f boot/code471-probe.mk pack
```
完全断电，进入 MaskROM，打开 UART 1500000 8N1，然后：
```sh
sudo timeout -k 2s 15s rkdeveloptool db out/code471-probe/rk3588-code471-probe.bin
```
探测不返回，ROM 无法继续时超时属于预期行为。观察 UART 和实际镜像地址，之后断电重启。无输出时记录主机结果及 UART 输出，不要直接认定执行失败。本探测并非功能完整的 DDR Loader。提交时尚未验证打包兼容性和目标板执行。
