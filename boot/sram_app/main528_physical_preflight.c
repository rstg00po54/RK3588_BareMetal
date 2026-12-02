/* Locked physical preflight. No write to MMIO or DDR, no policy changes.
 * Uses existing EL3 abort recovery, and reports only through SRAM status. */
#include "../ddr_cold/cold528_guard.h"
extern int probe32(uintptr_t, uint32_t *);
volatile uint32_t main528_preflight_status;
volatile uintptr_t main528_preflight_address;
volatile uint64_t main528_preflight_esr, main528_preflight_elr, main528_preflight_far;
struct cold528_snapshot main528_preflight_snapshot;
static void halt(void)
{
    for (;;)
        __asm__ volatile("wfe");
}
void boot_fatal(uint64_t e, uint64_t l, uint64_t f)
{
    main528_preflight_esr = e;
    main528_preflight_elr = l;
    main528_preflight_far = f;
    main528_preflight_status = 0x528e00fe;
    halt();
}
static int allowed(uintptr_t a)
{
    if (a & 3)
        return 0;
    if ((a >= 0xfd58a208UL && a <= 0xfd58a214UL) || a == 0xf7010014UL || a == 0xfd8d8110UL ||
        a == 0xfd7c0280UL || a == 0xfd7c0304UL)
        return 1;
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t p = 0xfd800000UL + ch * 0x4000UL;
        if (a == p || a == p + 4 || a == p + 0x20 || a == p + 0x24 || a == p + 0xa00 ||
            a == 0xfd7c0000UL + 4 * (0x294 + ch + ch / 2) ||
            a == (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL) + 0x130 + (ch & 1) * 4)
            return 1;
    }
    return 0;
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    (void)ctx;
    uint32_t v;
    main528_preflight_address = a;
    if (!allowed(a))
    {
        main528_preflight_status = 0x528e00fd;
        halt();
    }
    if (!probe32(a, &v))
    {
        main528_preflight_status = 0x528e00fc;
        halt();
    }
    return v;
}
void boot_main(void)
{
    main528_preflight_status = 0x528e0001;
    uint64_t sctlr, el, freq;
    __asm__ volatile("mrs %0, sctlr_el3" : "=r"(sctlr));
    __asm__ volatile("mrs %0, CurrentEL" : "=r"(el));
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    if (el != 12 || (sctlr & 0x1005) || freq != 24000000)
    {
        main528_preflight_status = 0x528e00fb;
        return;
    }
    const struct cold_io i = {0, rd, 0, 0};
    int rc = cold528_snapshot(&i, &main528_preflight_snapshot);
    main528_preflight_status = rc ? 0x528e0002 : 0x528e0000;
    /* Successful snapshot is not proof of a fresh power cycle. Always stop. */
}
