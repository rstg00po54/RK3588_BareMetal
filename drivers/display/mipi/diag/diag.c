// SPDX-License-Identifier: GPL-2.0-only
#include <stdint.h>
#ifndef DIAG_UART_BASE
#error Define DIAG_UART_BASE for an already initialized DW APB UART
#endif
volatile uint64_t diag_fault[4];
static uint32_t read32(uintptr_t a)
{
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t v = *(volatile uint32_t *)a;
    __asm__ volatile("dsb sy" ::: "memory");
    return v;
}
static void putc_uart(char c)
{
    for (unsigned i = 0; i < 100000; i++)
    {
        if (read32((uintptr_t)DIAG_UART_BASE + 0x14) & (1u << 5))
        {
            *(volatile uint32_t *)(uintptr_t)DIAG_UART_BASE = (uint8_t)c;
            __asm__ volatile("dsb sy" ::: "memory");
            return;
        }
    }
}
static void puts_uart(const char *s)
{
    while (*s)
        putc_uart(*s++);
}
static void hex(uint64_t v, unsigned n)
{
    static const char digits[] = "0123456789abcdef";
    while (n)
    {
        --n;
        putc_uart(digits[(v >> (n * 4)) & 15u]);
    }
}
void diag_main(uint64_t el)
{
    static const uintptr_t regs[] = {0xfd7c04c8, 0xfd7c04cc, 0xfd7c08d4, 0xfd7c0ad4, 0xfd7c0a0c,
                                     0xfd7c0a10, 0xfd7f0a10, 0xfd8d8150, 0xfd8d8290, 0xfd8d81f8,
                                     0xfd8d810c, 0xfd8d8118, 0xfd8d8120};
    puts_uart("\r\n[MIPI-DIAG] EL");
    hex(el >> 2, 1);
    puts_uart("\r\n");
    for (unsigned i = 0; i < sizeof regs / sizeof regs[0]; i++)
    {
        hex(regs[i], 8);
        puts_uart(" = ");
        hex(read32(regs[i]), 8);
        puts_uart("\r\n");
    }
    puts_uart("[MIPI-DIAG] END; no display register writes\r\n");
}
