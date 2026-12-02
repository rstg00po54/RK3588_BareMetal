#include <stdint.h>
extern int probe32(uint64_t, uint32_t *), probe_store32(uint64_t, uint32_t);
#define UART 0xfeb50000ull
static void put(char c)
{
    uint32_t x;
    for (unsigned j = 0; j < 100000; j++)
    {
        if (!probe32(UART + 0x14, &x))
            return;
        if (x & 32)
        {
            (void)probe_store32(UART, (unsigned char)c);
            return;
        }
    }
}
static void msg(const char *s)
{
    while (*s)
    {
        if (*s == '\n')
            put('\r');
        put(*s++);
    }
}
static void hex(uint64_t v)
{
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15]);
    put('\r');
    put('\n');
}
void boot_fatal(uint64_t e, uint64_t l, uint64_t f)
{
    msg("FATAL ESR/ELR/FAR\n");
    hex(e);
    hex(l);
    hex(f);
    for (;;)
        __asm__ volatile("wfe");
}
static int uart(void)
{
    static const struct
    {
        uint64_t a;
        uint32_t v;
    } init[] = {{0xfd5f4000ull, 0x0ff00880},
                {0xfd5f800cull, 0x0ff00aa0},
                {UART + 0xc, 0x83},
                {UART, 1},
                {UART + 4, 0},
                {UART + 0xc, 3},
                {UART + 0x98, 1},
                {UART + 4, 0},
                {UART + 8, 7}};
    for (unsigned j = 0; j < sizeof init / sizeof init[0]; j++)
        if (!probe_store32(init[j].a, init[j].v))
            return -1;
    return 0;
}
/* Sparse cold SRAM check only; don't touch the active image or DDR. */
static const uint64_t addr[] = {0xff006000ull, 0xff008000ull, 0xff0093ccull,
                                0xff016000ull, 0xff018000ull, 0xff0193ccull};
void boot_main(void)
{
    uint32_t old[6], v;
    unsigned n = 0, ok = 1;
    if (uart())
        return;
    msg("DDR1848 SRAM PROBE V1\n");
    for (unsigned i = 0; i < 6; i++)
    {
        msg("SAVE ");
        hex(addr[i]);
        if (!probe32(addr[i], &old[i]))
        {
            msg("READ ABORT\n");
            return;
        }
    }
    for (unsigned i = 0; i < 6; i++)
    {
        msg("WRITE ");
        hex(addr[i]);
        n = i + 1;
        if (!probe_store32(addr[i], 0x18480000u + 0x101u * i))
        {
            ok = 0;
            break;
        }
    }
    if (ok)
        for (unsigned i = 0; i < 6; i++)
        {
            if (!probe32(addr[i], &v) || v != 0x18480000u + 0x101u * i)
            {
                msg("ALIAS OR READBACK FAIL ");
                hex(addr[i]);
                ok = 0;
                break;
            }
        }
    while (n)
    {
        --n;
        if (!probe_store32(addr[n], old[n]))
        {
            msg("RESTORE ABORT ");
            hex(addr[n]);
            ok = 0;
        }
    }
    for (unsigned i = 0; i < 6; i++)
        if (!probe32(addr[i], &v) || v != old[i])
        {
            msg("RESTORE VERIFY FAIL ");
            hex(addr[i]);
            ok = 0;
        }
    msg(ok ? "SRAM SPARSE PASS\n" : "SRAM SPARSE FAIL\n");
    msg("NO DDR INIT; POWER CYCLE\n");
}
