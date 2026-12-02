#include <stdint.h>
/* DDR-resident read-only OTG0 DWC3 probe. Call SRAM guarded reader and UART
 * reporter using explicit ABI; never reset, acknowledge or write USB MMIO. */
__asm__(".pushsection .text.entry,\"ax\",%progbits\n"
        ".global stage2_entry\nstage2_entry:\n"
        "stp x19,x30,[sp,#-16]!\nmov x19,sp\nmov sp,x0\n"
        "mov x3,x1\nmov x4,x2\nadr x0,__bss_start\nadr x1,__bss_end\n"
        "1: cmp x0,x1\nb.hs 2f\nstr wzr,[x0],#4\nb 1b\n"
        "2: mov x0,x3\nmov x1,x4\nbl stage2_main\n"
        "mov sp,x19\nldp x19,x30,[sp],#16\nret\n.popsection\n");
static volatile uint32_t zeroed;
typedef int (*reader)(uint64_t, uint32_t *);
typedef void (*reporter)(const char *, uint64_t);
uint32_t stage2_main(reader read, reporter report)
{
    /* Core capabilities, PHY, event ring and enabled endpoint commands.
  * Do not dereference inherited DMA pointers or acknowledge pending events. */
    static const uint16_t off[] = {0xc120, 0xc110, 0xc118, 0xc144, 0xc14c, 0xc200, 0xc2c0,
                                   0xc400, 0xc404, 0xc408, 0xc40c, 0xc700, 0xc704, 0xc708,
                                   0xc70c, 0xc720, 0xc80c, 0xc81c, 0xc82c, 0xc83c};
    if (zeroed)
        return 1;
    for (unsigned j = 0; j < sizeof off / sizeof off[0]; j++)
    {
        uint64_t a = 0xfc000000ull + off[j];
        uint32_t v = 0;
        int ok = read(a, &v);
        report("USB REG ", a);
        report(ok ? "USB VAL " : "USB ABORT ", ok ? v : 0);
        if (!ok)
            return 2;
    }
    zeroed = 0xdd061848u;
    return zeroed;
}
