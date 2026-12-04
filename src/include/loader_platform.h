#ifndef LOADER_PLATFORM_H
#define LOADER_PLATFORM_H
#include <stdint.h>
/* 常驻 Loader 的最小 AArch64 物理访问接口。
 * 不改变时钟、MMU/cache 或设备初始化；调用者管理超时和屏障。 */
#define LOADER_UART_BASE 0xfeb50000UL
static inline void loader_dsb(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}
static inline uint32_t loader_mmio_read32(uintptr_t addr) {
    return *(volatile uint32_t *)addr;
}
static inline void loader_mmio_write32(uintptr_t addr, uint32_t value) {
    *(volatile uint32_t *)addr = value;
}
static inline uint64_t loader_counter_ticks(void) {
    uint64_t ticks;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(ticks));
    return ticks;
}
/* eMMC 保留 0x8000 次轮询及写后 DSB；USB 保留 100000 次轮询且无额外 DSB。 */
static inline void loader_uart_putc(char ch, unsigned polls, unsigned sync) {
    for (unsigned i = 0; i < polls; ++i) {
        if (loader_mmio_read32(LOADER_UART_BASE + 0x14u) & 32u) {
            loader_mmio_write32(LOADER_UART_BASE, (uint8_t)ch);
            if (sync)
                loader_dsb();
            return;
        }
    }
}
#endif
