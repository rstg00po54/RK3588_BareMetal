#include "internal.h"

void usb_diag(void) {
    snapshot();
    val("GCTL ", rk3588_dwc3_read(0xc110));
    val("GUCTL1 ", rk3588_dwc3_read(0xc11c));
    val("GBUSERRADDR0 ", rk3588_dwc3_read(0xc130));
    val("GBUSERRADDR1 ", rk3588_dwc3_read(0xc134));
    val("GDBGLTSSM ", rk3588_dwc3_read(0xc164));
    val("SOF events ", usb_sof_events);
    val("GUSB2PHYCFG ", rk3588_dwc3_read(0xc200));
    val("DCFG ", rk3588_dwc3_read(0xc700));
    val("DEVTEN ", rk3588_dwc3_read(0xc708));
    val("DALEPENA ", rk3588_dwc3_read(0xc720));
    val("DEPCMD0 ", rk3588_dwc3_read(0xc80c));
    val("DEPCMD1 ", rk3588_dwc3_read(0xc81c));
    val("EP0 OUT start result ", ep0_start_cmd[0]);
    val("EP0 IN start result ", ep0_start_cmd[1]);
    val("EP0 OUT resource ", (ep0_start_cmd[0] >> 16) & 127u);
    val("EP0 IN resource ", (ep0_start_cmd[1] >> 16) & 127u);
    val("EP0 connect modify count ", ep0_modify_count);
    val("USB idle recoveries ", usb_recoveries);
    val("Bulk OUT resource ", bulk_out_resource);
    val("GTXFIFOSIZ0 ", rk3588_dwc3_read(0xc300));
    val("GTXFIFOSIZ1 ", rk3588_dwc3_read(0xc304));
    val("GRXFIFOSIZ0 ", rk3588_dwc3_read(0xc380));
    val("GSBUSCFG0 ", rk3588_dwc3_read(0xc100));
    val("GSBUSCFG1 ", rk3588_dwc3_read(0xc104));
    val("GUSB3PIPECTL0 ", rk3588_dwc3_read(0xc2c0));
    val("USB3OTG0 CON1 ", rk3588_dwc3_soc_read(0xfd5ac01cul));
    val("USB2 UTMI status ", rk3588_dwc3_soc_read(USB2_GRF + 0xc0));
    val("link state ", (rk3588_dwc3_read(DSTS) >> 18) & 15u);
    val("frame ", (rk3588_dwc3_read(DSTS) >> 3) & 0x3fffu);
    val("UTMI width ", usb_phy_width);
    val("UTMI free clock ", usb_freeclk);
    val("events total ", usb_events);
    val("device events ", usb_device_events);
    val("bus resets ", resets4);
    val("connects ", connects4);
    val("setup requests ", setups4);
    val("EP0 phase ", phase4);
    val("EP0 TRB size ", trb4[2]);
    val("EP0 TRB ctrl ", trb4[3]);
    for (unsigned i = 0; i < usb_events && i < 16; ++i)
        val("initial event ", usb_trace[i]);
}
static const struct dwc3_ep_io ep_io = {.read = rk3588_dwc3_read, .write = rk3588_dwc3_write, .wait = wait, .error = val};
int end_transfer4(unsigned ep, unsigned resource) {
    return dwc3_ep_end_transfer(&ep_io, LOADER_USB_LEGACY, ep, resource);
}
int cmd4(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2) {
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
static int submit4(unsigned ep, volatile uint32_t *trb, uintptr_t addr,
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

int xfer4(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type) {
    return submit4(ep, trb4, (uintptr_t)buf, len, type);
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
    return submit4(ep, trb, a, len, 1);
}
#if EMMC_WL_SECTORS
/* 仅 phase 7 的完整 WRITE_LBA payload 使用共享缓冲，包含单扇区。 */
int wl_out(unsigned len) {
    if (S.bulk_phase != 7 || !len || len > READ_MAX_SECTORS * 512u || len != wl_count * 512u ||
        !read_guards())
        return 0;
    return submit4(2, OUT_TRB, READ_BUF_ADDR, len, 1);
}
#endif
void storage_summary(void) {
    if (!storage_ready || !emmc_probe_card()) {
        msg("eMMC: unavailable; hotload only\n");
        return;
    }
#if EMMC_ERASE_TEST
    unsigned group = emmc_probe_erase_group();
    const struct rk3588_mmc_card *ec = emmc_probe_card();
    if (emmc_erase_user_ok(ec->sectors, group, 0, group)) {
        msg("Erase: full user area (aligned requests)\n");
        dec("Erase group: ", group, " sectors");
    } else
        msg("Erase unavailable: unsupported group geometry\n");
#endif
#if EMMC_WL_SECTORS
    msg("eMMC: full user-area read/write enabled\n");
    dec("Write max sectors/request: ", 128, "");
#if EMMC_WL_DMA_EXT_CSD
    msg("Write policy: ADMA2 EXT_CSD\n");
#endif
#if EMMC_WL_FAST_VERIFY
#if EMMC_WL_TUNED_VERIFY
#if EMMC_WL_CACHE_VERIFY
    msg("Write verification: batch ADMA2 + scoped DCache\n");
#else
    msg("Write verification: batch ADMA2 + paired memory\n");
#endif
#else
    msg("Write verification: batch ADMA2\n");
#endif
#else
    msg("Write verification: sector-by-sector PIO\n");
#endif
#elif defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    msg("eMMC: rl enabled; private 4-sector write test only\n");
    dec("Test start LBA: ", EMMC_WRITE_TEST_LBA, "");
#else
    msg("eMMC: read-only (rl)\n");
#endif
}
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
        if (!cmd4(ep, 1, p0, p1, 0)) {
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
