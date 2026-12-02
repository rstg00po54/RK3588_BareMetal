#include <stdint.h>
/* AAPCS64 wrapper: x0 = aligned DDR stack top. Return on original SRAM stack. */
__asm__(".pushsection .text.entry,\"ax\",%progbits\n"
        ".global stage2_entry\nstage2_entry:\n"
        "stp x19,x30,[sp,#-16]!\nmov x19,sp\nmov sp,x0\n"
        "adr x0,__bss_start\nadr x1,__bss_end\n"
        "1: cmp x0,x1\nb.hs 2f\nstr wzr,[x0],#4\nb 1b\n"
        "2: bl stage2_main\nmov sp,x19\nldp x19,x30,[sp],#16\nret\n.popsection\n");
static volatile uint32_t seed = 0x1848c001u;
static volatile uint32_t zeroed;
uint32_t stage2_main(void)
{
    volatile uint32_t local[4];
    if (seed != 0x1848c001u || zeroed)
        return 1;
    local[0] = seed;
    local[3] = ~local[0];
    if (local[0] != (uint32_t)~local[3])
        return 2;
    zeroed = 0xdd061848u;
    volatile uint32_t *uart = (volatile uint32_t *)(uintptr_t)0xfeb50000ull;
    for (const char *s = "DDR C STAGE2\r\n"; *s; s++)
    {
        unsigned n = 100000;
        while (!(uart[5] & 32u))
            if (!--n)
                return 3;
        uart[0] = (unsigned char)*s;
    }
    return zeroed;
}
