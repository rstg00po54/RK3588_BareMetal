#include "internal.h"

/* Controller adapter and board-specific hardware policy. */
/* Service-specific timeout reporting; the hardware driver owns MMIO. */
int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    return rk3588_dwc3_wait(off, mask, want, ms, val);
}
int reset_device(void) {
    return rk3588_dwc3_reset(val);
}

/* Whitelist of documented/read-only configuration and status addresses.
 * Capture without UART output so enumeration timing is not changed by logs.
 * Entry is CODE472 entry, after CODE471 handoff, not raw BootROM state. */
static const uint32_t usb_reglist[] = {
    0xfd5ac01c, 0xfd5d0000, 0xfd5d0004, 0xfd5d0008, 0xfd5d000c, 0xfd5d0010, 0xfd5d00c0, 0xfd7c08a8,
    0xfd7c0928, 0xfd7c0aa8, 0xfd7c0b20, 0xfd7f0338, 0xfd7f0810, 0xfd7f0a10, 0xfc00c100, 0xfc00c104,
    0xfc00c110, 0xfc00c11c, 0xfc00c120, 0xfc00c12c, 0xfc00c130, 0xfc00c134, 0xfc00c164, 0xfc00c140,
    0xfc00c144, 0xfc00c148, 0xfc00c14c, 0xfc00c150, 0xfc00c200, 0xfc00c2c0, 0xfc00c300, 0xfc00c304,
    0xfc00c380, 0xfc00c400, 0xfc00c404, 0xfc00c408, 0xfc00c40c, 0xfc00c700, 0xfc00c704, 0xfc00c708,
    0xfc00c70c, 0xfc00c720, 0xfc00c80c, 0xfc00c81c};
#define USB_REG_N (sizeof(usb_reglist) / sizeof(usb_reglist[0]))
uint32_t usb_reg_entry[USB_REG_N], usb_reg_armed[USB_REG_N];
unsigned usb_entry_valid, usb_armed_valid;
void usb_reg_capture(uint32_t *dst) {
    for (unsigned i = 0; i < USB_REG_N; ++i)
        dst[i] = rk3588_dwc3_soc_read(usb_reglist[i]);
}
void usb_reg_compare(void) {
    msg(LOADER_USB_LEGACY ? "USB snapshot legacy takeover\n"
                          : "USB snapshot current initialization\n");
    if (!usb_entry_valid || !usb_armed_valid) {
        msg("USB snapshot incomplete\n");
        return;
    }
    msg("USBREG address / entry / armed / live (hex)\n");
    for (unsigned i = 0; i < USB_REG_N; ++i) {
        uint32_t v[4] = {usb_reglist[i], usb_reg_entry[i], usb_reg_armed[i],
                         rk3588_dwc3_soc_read(usb_reglist[i])};
        msg("USBREG ");
        for (unsigned j = 0; j < 4; ++j) {
            for (int b = 28; b >= 0; b -= 4)
                put("0123456789abcdef"[(v[j] >> b) & 15u]);
            if (j != 3)
                put(' ');
        }
        msg("\n");
    }
}
#if LOADER_USB_MST23
/* Experimental board policy: the same CODE472 works after MaskROM
 * with both MST23 registers = 0xffff0000; autonomous eMMC has
 * 0xffffffff. Match only that master's measured low half. Preserve
 * upper half, all other masters, region maps and enable controls.
 * Run with DWC3 stopped, before programming the DMA event ring.
 * Not a production secure-memory policy; master identity inferred
 * from the paired board snapshots, not yet verified by hardware test. */
int usb_mst23_policy(void) {
    static const uintptr_t addr[] = {0xfe03009cu, 0xfe03809cu};
    uint32_t saved[2];
    if ((rk3588_dwc3_read(DCTL) & RUN) || !(rk3588_dwc3_read(DSTS) & HALT)) {
        msg("USB MST23 policy refused: controller not halted\n");
        return 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        saved[i] = rk3588_dwc3_soc_read(addr[i]);
        debug_val("USB MST23 before ", ((uint64_t)addr[i] << 32) | saved[i]);
        if ((saved[i] & 0xffff0000u) != 0xffff0000u ||
            ((saved[i] & 0xffffu) != 0xffffu && (saved[i] & 0xffffu) != 0)) {
            val("USB MST23 unexpected value ", ((uint64_t)addr[i] << 32) | saved[i]);
            msg("USB MST23 unexpected baseline; no write\n");
            return 0;
        }
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (saved[i] & 0xffffu)
            *(volatile uint32_t *)addr[i] = saved[i] & 0xffff0000u;
        barrier();
        uint32_t got = rk3588_dwc3_soc_read(addr[i]);
        debug_val("USB MST23 after ", ((uint64_t)addr[i] << 32) | got);
        if (got != (saved[i] & 0xffff0000u)) {
            val("USB MST23 failed readback ", ((uint64_t)addr[i] << 32) | got);
            for (unsigned j = 0; j <= i; ++j) {
                *(volatile uint32_t *)addr[j] = saved[j];
                barrier();
                val("USB MST23 rollback ", ((uint64_t)addr[j] << 32) | rk3588_dwc3_soc_read(addr[j]));
            }
            msg("USB MST23 readback failed\n");
            return 0;
        }
    }
    debug_msg("USB MST23 policy PASS\n");
    return 1;
}
#endif

/* Read-only firewall snapshot, documented ranges from TF-A RK3588
 * drivers/secure/secure.h. Do not modify master permissions or regions.
 * Compare the exact same loader in MaskROM and autonomous eMMC boot. */
void usb_dma_firewall(void) {
    static const struct {
        uint32_t base;
        unsigned regions, masters, controls;
    } fw[] = {{0xfe030000u, 16, 42, 1}, {0xfe038000u, 8, 43, 1}, {0xfe010000u, 16, 2, 4}};
    msg("USB DMA firewall read-only address/value\n");
    for (unsigned k = 0; k < sizeof(fw) / sizeof(fw[0]); ++k) {
        for (unsigned group = 0; group < 3; ++group) {
            unsigned n = group == 0 ? fw[k].regions : group == 1 ? fw[k].masters : fw[k].controls;
            unsigned off = group == 0 ? 0 : group == 1 ? 0x40 : 0xf0;
            for (unsigned i = 0; i < n; ++i) {
                uint32_t a = fw[k].base + off + i * 4;
                uint32_t v = rk3588_dwc3_soc_read(a);
                val("FW address/value ", ((uint64_t)a << 32) | v);
            }
        }
    }
    val("USB DMA bus error low ", rk3588_dwc3_read(0xc130));
    val("USB DMA bus error high ", rk3588_dwc3_read(0xc134));
}
void snapshot(void) {
    val("dctl ", rk3588_dwc3_read(DCTL));
    val("dsts ", rk3588_dwc3_read(DSTS));
    val("gevntadrlo ", rk3588_dwc3_read(0xc400));
    val("gevntadrhi ", rk3588_dwc3_read(0xc404));
    val("gevntsiz ", rk3588_dwc3_read(0xc408));
    val("gevntcount ", rk3588_dwc3_read(CNT));
}
/* 保留寄存器读取动作，仅控制正常值的输出。失败值继续使用 val。 */
void usb_hw_debug_value(const char *s, uint64_t v) {
    debug_val(s, v);
}
static void usb_hw_log(const char *s) {
    if (loader_log_verbose || !(s[0]=='U' && s[1]=='S' && s[2]=='B' &&
        s[3]==' ' && s[4]=='H' && s[5]=='W' && s[6]==' ' &&
        s[7]>='1' && s[7]<='5' && s[8]=='/'))
        msg(s);
}
const struct rk3588_usb2_io usb_hw_io = {.read = rk3588_dwc3_read,
                                         .write = rk3588_dwc3_write,
                                         .soc_read = rk3588_dwc3_soc_read,
                                         .soc_mask = rk3588_dwc3_soc_mask,
                                         .delay_ms = delay,
                                         .halt = rk3588_dwc3_halt,
                                         .device_reset = reset_device,
                                         .log = usb_hw_log,
                                         .value = val,
                                         .debug_value = usb_hw_debug_value};

/* Endpoint resources and DMA transfers. */
static const struct dwc3_ep_io ep_io = {.read = rk3588_dwc3_read, .write = rk3588_dwc3_write, .wait = wait, .error = val};
int endpoint_end_transfer(unsigned ep, unsigned resource) {
    return dwc3_ep_end_transfer(&ep_io, LOADER_USB_LEGACY, ep, resource);
}
int endpoint_command(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2) {
    uint32_t result;
    if (!dwc3_ep_command(&ep_io, LOADER_USB_LEGACY, ep, cmd, p0, p1, p2, &result))
        return 0;
    if (cmd == 6) {
        if (ep < 2)
            ep0_start_cmd[ep] = result;
        if (ep == 2)
            bulk_out_resource = (result >> 16) & 127u;
    }
    return 1;
}

/* The driver owns TRB submission; the service tracks its endpoint resources. */
static int endpoint_submit(unsigned ep, volatile uint32_t *trb, uintptr_t addr,
                   unsigned len, unsigned type) {
    uint32_t result;
    if (!dwc3_ep_submit(&ep_io, LOADER_USB_LEGACY, ep, trb, addr, len, type,
                        barrier, &result))
        return 0;
    if (ep < 2)
        ep0_start_cmd[ep] = result;
    if (ep == 2)
        bulk_out_resource = (result >> 16) & 127u;
    return 1;
}

int ep0_transfer(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type) {
    return endpoint_submit(ep, ep0_trb, (uintptr_t)buf, len, type);
}

int bulk_guards(void) {
    for (unsigned j = 0; j < 16; ++j) {
        if (((volatile uint32_t *)USB_DMA_ADDR(0x7c0u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xa00u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xbc0u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xe00u))[j] != MARK)
            return 0;
    }
    return 1;
}
int read_guards(void) {
    for (unsigned j = 0; j < 16; ++j) {
        if (READ_PRE[j] != MARK || READ_POST[j] != MARK)
            return 0;
#if LOADER_USB_DMA_IRAM
        if (((volatile uint32_t *)(USB_LARGE_BUF - 64))[j] != MARK ||
            ((volatile uint32_t *)(USB_LARGE_BUF + READ_MAX_SECTORS * 512u))[j] != MARK)
            return 0;
#endif
    }
    return 1;
}
int bulk_xfer(unsigned ep, unsigned len) {
    /* A rejected data-IN CBW can terminate its data stage with a
     * zero-length IN packet, then return a failed CSW. Never accept
     * a zero-length OUT or use ZLP for ordinary successful reads. */
    if ((ep != 2 && ep != 3) ||
        (!len && (ep != 3 || S.bulk_phase != 2 || !S.csw_status || S.in_len != 0 || !S.residue)) ||
        len > (ep == 2 ? BULK_LEN : READ_MAX_SECTORS * 512u))
        return 0;
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    uintptr_t a =
        ep == 3 && len > BULK_LEN ? READ_BUF_ADDR : (uintptr_t)(ep == 2 ? BULK_OUT : BULK_IN);
#if LOADER_USB_DMA_IRAM
    /* The eMMC master keeps the proven DDR ADMA area. CPU copies
     * finished data to IRAM, so USB never accesses DDR. */
    if (ep == 3 && len > BULK_LEN) {
        if (!read_guards())
            return 0;
        const volatile uint8_t *src = (const volatile uint8_t *)READ_BUF_ADDR;
        volatile uint8_t *dst = (volatile uint8_t *)USB_LARGE_BUF;
        for (unsigned i = 0; i < len; ++i)
            dst[i] = src[i];
        barrier();
        if (!read_guards())
            return 0;
        a = USB_LARGE_BUF;
    }
#endif
    return endpoint_submit(ep, trb, a, len, 1);
}
#if EMMC_WL_SECTORS
/* 仅 phase 7 的完整 WRITE_LBA payload 使用共享缓冲，包含单扇区。 */
int wl_out(unsigned len) {
    if (S.bulk_phase != 7 || !len || len > READ_MAX_SECTORS * 512u || len != wl_count * 512u ||
        !read_guards())
        return 0;
    return endpoint_submit(2, OUT_TRB, READ_BUF_ADDR, len, 1);
}
#endif
int bulk_start(void) {
    unsigned mps = S.speed == 0 ? 512 : 64;
    uint32_t fifo = rk3588_dwc3_read(0xc304);
    debug_val("tx fifo1 ", fifo);
    if (!(fifo & 0xffffu)) {
        msg("bulk fifo1 empty\n");
        return 0;
    }
    for (unsigned ep = 2; ep <= 3; ++ep) {
        unsigned p0 = (2u << 1) | (mps << 3) | (ep == 3 ? (1u << 17) : 0);
        unsigned p1 = (ep << 25) | (1u << 8) | (1u << 10);
        if (!endpoint_command(ep, 1, p0, p1, 0)) {
            val("bulk config fail ep ", ep);
            return 0;
        }
    }
    rk3588_dwc3_write(0xc720, 15);
    S.bulk_phase = 1;
    if (!bulk_xfer(2, BULK_LEN))
        return 0;
    msg(S.speed == 0 ? "USB: High Speed (480 Mbps) [OK]\n" : "USB: Full Speed (12 Mbps) [OK]\n");
    msg("RockUSB: ready\n");
    storage_summary();
    return 1;
}
/* USB BOT 的 CBW=31 字节、CSW=13 字节，均为小端字段。
 * OUT TRB 按最大包长提交，短包完成后从残余长度计算真实长度。
 * V5 不声明任何存储能力，也不伪造芯片/Flash 信息。 */
volatile unsigned char *rock_in(void) {
    return (volatile unsigned char *)BULK_IN;
}
