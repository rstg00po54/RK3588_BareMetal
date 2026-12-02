/* V6: 在已经实测通过的 RockUSB V5.1 入口前进行 eMMC 只读探测。
 * 不写 CRU/PHY/SDHCI，不发送 MMC 命令，不访问 eMMC 用户区。
 * 恢复 VBAR 后运行原 RockUSB，不修改稳定版本的 USB 状态机。 */
#define usb_main rockusb_main
#include "usb_rock472.c"
#undef usb_main

extern int emmc_read32(uint64_t a, uint32_t *v);
extern int emmc_read16(uint64_t a, uint32_t *v);
extern char emmc_vectors[];
__asm__(".pushsection .text.emmc_guard,\"ax\",%progbits\n"
        ".global emmc_read32,emmc_read16\n"
        "emmc_read32:\n"
        "1: ldr w2,[x0]\nstr w2,[x1]\nmov w0,#1\nret\n"
        "emmc_read16:\n"
        "2: ldrh w2,[x0]\nstr w2,[x1]\nmov w0,#1\nret\n"
        "3: mov w0,#0\nret\n"
        "emmc_sync:\n"
        "mrs x3,esr_el3\nlsr x3,x3,#26\ncmp x3,#0x25\nb.ne emmc_fatal\n"
        "mrs x3,elr_el3\nadr x4,1b\ncmp x3,x4\nb.eq 4f\n"
        "adr x4,2b\ncmp x3,x4\nb.ne emmc_fatal\n"
        "4: adr x3,3b\nmsr elr_el3,x3\neret\n"
        "emmc_fatal:\nwfe\nb emmc_fatal\n"
        ".balign 2048\n.global emmc_vectors\nemmc_vectors:\n"
        ".macro evslot target\nb \\target\n.balign 128\n.endm\n"
        "evslot emmc_sync\n"
        "evslot emmc_fatal\n"
        "evslot emmc_fatal\n"
        "evslot emmc_fatal\n"
        "evslot emmc_sync\n"
        ".rept 11\nevslot emmc_fatal\n.endr\n"
        ".popsection\n");

static void emmc_snapshot(void) {
    uint64_t old;
    __asm__ volatile("mrs %0,vbar_el3" : "=r"(old));
    uintptr_t vec;
    __asm__ volatile("adr %0,emmc_vectors" : "=r"(vec));
    if (vec & 2047u) {
        msg("EMMC VECTOR ALIGN FAIL\n");
        return;
    }
    __asm__ volatile("msr vbar_el3,%0; isb" :: "r"(vec) : "memory");
    static const struct {
        uint32_t addr;
        unsigned half;
    } regs[] = {
        {0xfd7c0434u, 0},
        {0xfe2e0024u, 0},
        {0xfe2e002cu, 1},
        {0xfe2e003eu, 1},
        {0xfe2e0040u, 0},
        {0xfe2e0044u, 0},
        {0xfe2e00feu, 1},
        {0xfe2e052cu, 0},
        {0xfe2e0840u, 0},
    };
    unsigned ok = 0;
    msg("\nSELF USBPLUG V6 EMMC READONLY PROBE\n");
    for (unsigned i = 0; i < sizeof regs / sizeof regs[0]; ++i) {
        uint32_t v = 0;
        int read_ok = regs[i].half ? emmc_read16(regs[i].addr, &v) :
                                      emmc_read32(regs[i].addr, &v);
        val("EMMC REG ", regs[i].addr);
        if (read_ok) {
            val("EMMC VAL ", v);
            ++ok;
        } else {
            msg("EMMC MMIO ABORT\n");
        }
    }
    __asm__ volatile("msr vbar_el3,%0; isb" :: "r"(old) : "memory");
    val("EMMC READ COUNT ", ok);
    msg("EMMC SNAPSHOT COMPLETE; NO MMC COMMANDS\n");
}

void usb_main(void) {
    emmc_snapshot();
    rockusb_main();
}
