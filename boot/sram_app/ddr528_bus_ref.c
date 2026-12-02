/* Original DDR CODE471 -> custom read-only CODE472, never flash. */
#include <stdint.h>

#define SYS(reg)                                                                                   \
    ({                                                                                             \
        uint64_t x;                                                                                \
        __asm__ volatile("mrs %0, " #reg : "=r"(x));                                               \
        x;                                                                                         \
    })
#define UART 0xfeb50000UL

static uint32_t raw(uintptr_t a)
{
    return *(volatile const uint32_t *)a;
}

static void tx(char c)
{
    for (unsigned j = 0; j < 1000000; j++)
        if (raw(UART + 0x14) & 0x20)
        {
            *(volatile uint32_t *)UART = (unsigned char)c;
            return;
        }
}

static void puts1(const char *s)
{
    while (*s)
    {
        if (*s == '\n')
            tx('\r');
        tx(*s++);
    }
}

static void flush(void)
{
    for (unsigned j = 0; j < 1000000; j++)
        if (raw(UART + 0x14) & 0x40)
            return;
}

static void val(const char *s, uint64_t v)
{
    puts1(s);
    puts1("0x");
    for (int n = 60; n >= 0; n -= 4)
        tx("0123456789ABCDEF"[(v >> n) & 15]);
    puts1("\n");
}

#include "ddr528_bus_snapshot.h"

static __attribute__((noreturn)) void stop(const char *s)
{
    puts1(s);
    flush();
    for (;;)
        __asm__ volatile("wfe");
}

void boot_fatal(uint64_t esr, uint64_t elr, uint64_t far)
{
    val("ESR ", esr);
    val("ELR ", elr);
    val("FAR ", far);
    stop("[BUS] FATAL\n");
}

void boot_main(void)
{
    puts1("[BUS] VENDOR REFERENCE; read only\n");
    val("SCTLR_EL3 ", SYS(SCTLR_EL3));
    val("SCR_EL3 ", SYS(SCR_EL3));

    if (SYS(CurrentEL) != 12 || (SYS(SCTLR_EL3) & 5))
        stop("[BUS] CPU context unsafe for physical read\n");

    bus_snapshot();
    stop("[BUS] vendor reference complete\n");
}
