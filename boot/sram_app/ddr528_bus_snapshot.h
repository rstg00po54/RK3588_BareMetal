#ifndef DDR528_BUS_SNAPSHOT_H
#define DDR528_BUS_SNAPSHOT_H
#include <stdint.h>
/* Read-only diagnostic shared by original-loader and independent runs.
 * probe32 recovers synchronous load aborts, not a stalled bus. No writes. */
extern int probe32(uintptr_t, uint32_t *);
static void bus_hex32(uint32_t v)
{
    for (int n = 28; n >= 0; n -= 4)
        tx("0123456789ABCDEF"[(v >> n) & 15]);
}
static int bus_reg(uintptr_t a)
{
    uint32_t v = 0;
    puts1("BUS ");
    bus_hex32((uint32_t)a);
    tx(' ');
    flush();
    int ok = probe32(a, &v);
    if (ok)
        bus_hex32(v);
    else
        puts1("ABORT");
    puts1("\n");
    flush();
    return ok;
}
static int bus_snapshot(void)
{
    /* Documented controller offsets and vendor-observed global addresses.
     * Include all four channels and both map banks; no scanning unknown MMIO. */
    static const uint32_t global[] = {
        0xfd58a208, 0xfd58a20c, 0xfd58a210, 0xfd58a214, 0xfd7c0280, 0xfd7c0304, 0xfd7c0594,
        0xfd8d8110, 0xfd8d8118, 0xfd8d8120, 0xfd8d8154, 0xfd8d8160, 0xfd8d8180, 0xfd8d8184,
        0xfd8d81d8, 0xfd59e010, 0xfd59800c,
        /* v1.18 ce24 writes these CRU registers in its late path. */
        0xfd7c0850, 0xfd7c0854, 0xfd7c0858, 0xfd7c085c, 0xfd7c0860, 0xfd7c0864};
    static const uint32_t ctl[] = {
        0x10000, 0x10008, 0x10010, 0x10014, 0x10180, 0x10184, 0x1018c, 0x10200, 0x10208, 0x10280,
        0x10500, 0x10508, 0x10510, 0x10514, 0x10518, 0x10580, 0x10584, 0x10600, 0x10608, 0x10664,
        0x10b80, 0x10b84, 0x10b88, 0x10b90, 0x10c80, 0x10c84, 0x10c90, 0x10c94, 0x10c9c, 0x10ca0,
        0x10ca4, 0x20000, 0x20004, 0x20008, 0x20090, 0x20114, 0x30004, 0x3000c, 0x30010, 0x30014,
        0x30018, 0x3001c, 0x30020, 0x30024, 0x30028, 0x3002c, 0x30030};
    static const uint32_t phy[] = {0,    4,    8,     0x10,  0x14,  0x18,  0x50,  0xb0,  0xb4, 0xb8,
                                   0xe8, 0xec, 0x3cc, 0x580, 0x688, 0xdc0, 0xdc4, 0xa2c, 0xbf4};
    for (unsigned j = 0; j < sizeof(global) / sizeof(global[0]); j++)
        bus_reg(global[j]);
    for (unsigned j = 0; j < 8; j++)
    {
        bus_reg(0xfd586300UL + 4 * j);
        bus_reg(0xfd587240UL + 4 * j);
    }
    /* Read-only DDR/DSU region state as defined by upstream TF-A secure.h.
     * No access-control writes or permission changes. */
    for (unsigned j = 0; j < 16; j++)
    {
        bus_reg(0xfe010000UL + 4 * j);
        bus_reg(0xfe030000UL + 4 * j);
    }
    for (unsigned j = 0; j < 2; j++)
        bus_reg(0xfe010040UL + 4 * j);
    for (unsigned j = 0; j < 42; j++)
        bus_reg(0xfe030040UL + 4 * j);
    for (unsigned j = 0; j < 4; j++)
        bus_reg(0xfe0100f0UL + 4 * j);
    bus_reg(0xfe0300f0UL);
    for (unsigned ch = 0; ch < 4; ch++)
    {
        uintptr_t b = 0xf7000000UL + ch * 0x1000000UL, p = 0xfe0c0000UL + ch * 0x10000UL;
        uintptr_t g = (ch < 2 ? 0xfd59c000UL : 0xfd59d000UL), k = 0x30 * (ch & 1);
        uintptr_t pc = 0xfd800000UL + ch * 0x4000UL;
        for (unsigned j = 0; j < sizeof(ctl) / sizeof(ctl[0]); j++)
            bus_reg(b + ctl[j]);
        for (unsigned j = 0; j < sizeof(phy) / sizeof(phy[0]); j++)
            bus_reg(p + phy[j]);
        bus_reg(g + k + 4);
        bus_reg(g + k + 0x18);
        bus_reg(g + k + 0x1c);
        bus_reg(g + k + 0x24);
        bus_reg(g + 0x130 + 4 * (ch & 1));
        bus_reg(pc);
        bus_reg(pc + 4);
        bus_reg(pc + 0x18);
        bus_reg(pc + 0x20);
        bus_reg(pc + 0x24);
        bus_reg(pc + 0x38);
        bus_reg(pc + 0x300);
        bus_reg(pc + 0xa00);
        /* TRM Part2 Table 1-1, DDRSCH registers 0..0x40. */
        for (unsigned j = 0; j <= 0x40; j += 4)
            bus_reg(0xfe000000UL + ch * 0x2000UL + j);
        uint32_t bank;
        if (probe32(b + 0x10008, &bank))
        {
            uintptr_t t = b + (bank & 3U) * 0x100000UL;
            bus_reg(t + 8);
            bus_reg(t + 0x38);
            bus_reg(t + 0x580);
            bus_reg(t + 0x604);
        }
    }
    puts1("[BUS] snapshot complete; read-only DDR probe follows\n");
    flush();
    int ok = bus_reg(0x02000000UL);
    /* In-range addresses with different channel-hash address bits. */
    bus_reg(0x02000020UL);
    bus_reg(0x02000040UL);
    bus_reg(0x02000060UL);
    bus_reg(0x00200000UL);
    bus_reg(0x10000000UL);
    puts1("[BUS] END\n");
    flush();
    return ok;
}
#endif
