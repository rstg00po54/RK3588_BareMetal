# CODE472 固定内存布局

本轮只合并 C 源码中的地址定义到 `include/loader_memory_map.h`，不移动链接段、DMA、应用或栈，也不修改 CODE471。原 loader_read_buffer.h 和 loader_usb_memory.h 保留兼容宏。编译期检查 DMA 对齐、64 字节哨兵和固定区间不重叠；IRAM 链接器约束仍由 probe-iram.ld 独立维护。

| 基址 | 区域 |
|---|---|
| 0x02002000 | DDR USB event ring/TRB 等 |
| 0x02100000 | 非共享模式 USB 读缓冲，64KiB |
| 0x02120000 | eMMC ADMA 描述符 |
| 0x02130000 | eMMC ADMA/USB 共享读写缓冲，64KiB |
| 0x02150000 | 独立写入读回缓冲，64KiB |
| 0x05000000 | 热载/自更新暂存，64KiB |
| 0x06000000 / 0x06200000 / 0x06400000 | 普通/MIPI/eMMC 应用槽 |
| 0x06600000..0x06603fff | 应用栈 |
| 0xff0c1000..0xff0d6fff | IRAM CODE472 + BSS |
| 0xff0d7000..0xff0dcfff | IRAM 栈 |
| 0xff0dd100 | 可选 IRAM USB ring |
| 0xff0de400 | 可选 IRAM USB 大缓冲 |

daily 默认使用 DDR DMA。地址集中化并不代表已验证所有物理内存或可随意使用未列出的地址。旧 CODE471 的 C 常量、链接脚本、MIPI 显存、MMU/cache 页表尚未统一。后续独立评估生命周期复用。

回归：构建 daily，正常启动设备，update-loader，断电上电核对 Build tag: daily-20261203-02，执行 info、usb probe、read。保留旧槽备份。该整理尚未交叉编译或实机验证。
