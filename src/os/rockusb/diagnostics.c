#include "internal.h"

/* Controller state and UART diagnostics. */
static void usb_diag(void) {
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
    val("bus resets ", usb_reset_count);
    val("connects ", usb_connect_count);
    val("setup requests ", ep0_setup_count);
    val("EP0 phase ", ep0_phase);
    val("EP0 TRB size ", ep0_trb[2]);
    val("EP0 TRB ctrl ", ep0_trb[3]);
    for (unsigned i = 0; i < usb_events && i < 16; ++i)
        val("initial event ", usb_trace[i]);
}

/* Performance formatting and accumulated counters. */
#if EMMC_ADMA_FAST
static void rockusb_perf_raw(const struct rockusb_read_stats *stats) {
    os_log_val("perf timer hz ", 24000000u);
    os_log_val("perf read requests ", stats->requests);
    os_log_val("perf bytes ", stats->bytes);
    os_log_val("perf dma ticks ", stats->dma);
    os_log_val("perf storage ticks ", stats->storage);
    os_log_val("perf usb in ticks ", stats->usb_in);
    os_log_val("perf csw ticks ", stats->csw);
    os_log_val("perf total ticks ", stats->total);
    os_log_val("perf max dma ticks ", stats->max_dma);
    os_log_val("perf span ticks ", stats->requests ? stats->last - stats->first : 0);
}
static void ms(const char *s, uint64_t t) {
    uint64_t us = t / 24u;
    os_log_msg(s);
    os_log_number(us / 1000u);
    os_log_put('.');
    unsigned frac = (unsigned)(us % 1000u);
    os_log_put('0' + frac / 100u);
    os_log_put('0' + frac / 10u % 10u);
    os_log_put('0' + frac % 10u);
    os_log_msg(" ms\n");
}
static void rockusb_perf_show(const struct rockusb_read_stats *stats) {
    os_log_dec("Read requests: ", stats->requests, "");
    os_log_dec("Read bytes: ", stats->bytes, " B");
    ms("eMMC DMA: ", stats->dma);
    ms("Storage total: ", stats->storage);
    ms("USB data IN: ", stats->usb_in);
    ms("USB status (CSW): ", stats->csw);
    ms("Slowest DMA: ", stats->max_dma);
    ms("Request total: ", stats->total);
    ms("Device elapsed: ", stats->requests ? stats->last - stats->first : 0);
}
#if EMMC_WL_SECTORS
static void rockusb_perf_write_show(const struct rockusb_write_stats *stats) {
    os_log_dec("Write requests: ", stats->requests, "");
    os_log_dec("Write bytes: ", stats->bytes, " B");
    ms("USB data OUT: ", stats->usb_out);
    ms("Prepare: ", stats->prepare);
    ms("  Card policy checks: ", stats->policy);
    ms("    Fresh policy: ", stats->fresh_policy);
    ms("    Cached policy: ", stats->cached_policy);
    ms("    EXT_CSD transfer: ", stats->ext_dma);
#if EMMC_WL_DMA_EXT_CSD
    ms("    EXT_CSD buffer/descriptor: ", stats->ext_prepare);
    ms("    EXT_CSD field checks: ", stats->ext_compare);
#endif
    ms("    CMD13 pre-check: ", stats->policy_status);
    ms("    Slowest policy check: ", stats->max_policy);
    ms("  Timing reset (outside prepare): ", stats->timing_reset);
    ms("  DMA descriptor setup: ", stats->descriptor);
    ms("eMMC program (DMA + busy): ", stats->program);
    ms("Card ready check: ", stats->ready);
    ms("Readback verification: ", stats->verify);
#if EMMC_WL_FAST_VERIFY
    ms("  Buffer preparation: ", stats->fill);
    ms("  Readback DMA + status: ", stats->readback);
    ms("  Memory comparison: ", stats->compare);
#endif
#if EMMC_WL_TUNED_VERIFY
    os_log_dec("Reused EXT_CSD checks: ", stats->policy_cached, " requests");
#if EMMC_WL_COMPACT_POLICY
    os_log_dec("CMD23 replaces pre-CMD13: ", stats->policy_cmd23, " requests");
#endif
#endif
    ms("Storage total: ", stats->storage);
    ms("USB status (CSW): ", stats->csw);
    ms("Request total: ", stats->total);
    ms("Device elapsed: ", stats->requests ? stats->last - stats->first : 0);
}
#endif
#endif

#if EMMC_ADMA_FAST
/* 只在完成的 RockUSB 读请求中累计时间；不增加逐请求串口输出。
 * 单核轮询，CBW -> eMMC -> USB IN -> CSW -> 下一个 CBW 串行拥有缓冲。 */
struct rockusb_read_stats read_perf;
uint64_t perf_begin, perf_data, perf_csw, perf_dma;
unsigned perf_bytes, perf_active;
static void perf_raw(void) {
    rockusb_perf_raw(&read_perf);
}
static void perf_show(void) {
    rockusb_perf_show(&read_perf);
}
#if EMMC_WL_SECTORS
static void perf_write_show(void) {
    rockusb_perf_write_show(&write_perf);
}
#endif
static void perf_clear(void) {
    read_perf = (__typeof__(read_perf)){0};
    perf_active = 0;
#if EMMC_WL_SECTORS
    write_perf = (__typeof__(write_perf)){0};
    wl_perf_pending = 0;
#endif
    msg("perf cleared\n");
}
#endif

/* USB-specific Shell commands. */
static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
int rockusb_shell_command(const char *s) {
    if (same(s, "usb")) {
        if (usb_mmio_ok)
            usb_diag();
        else
            raw_text("USB registers unavailable\r\n");
    } else if (same(s, "usb probe")) {
        if (!usb_service || usb_probe_pending || usb_probe_deadline || rockusb_busy() ||
            hot_state || app_pending || reboot_pending)
            raw_text("USB probe unavailable/busy\r\n");
        else {
            usb_probe_pending = 1;
            raw_text("USB SOF probe requested (100 ms)\r\n");
        }
    } else if (same(s, "usb fw")) {
        if (!usb_mmio_ok || !hot_cpu_ok() || rockusb_busy())
            raw_text("USB firewall snapshot unavailable/busy\r\n");
        else
            usb_dma_firewall();
    } else if (same(s, "usb regs")) {
        if (usb_mmio_ok)
            usb_reg_compare();
        else
            raw_text("USB registers unavailable\r\n");
    } else if (same(s, "usb retry8") || same(s, "usb retry16") || same(s, "usb retry8free") ||
               same(s, "usb retry16free") || same(s, "usb retrybsp")) {
        if (LOADER_USB_LEGACY || !usb_mmio_ok || usb_config || config_reported || S.bulk_phase ||
            hot_state || hot_jump || app_pending || app_display_touched() || reboot_pending)
            raw_text(
                "USB retry refused: configured/busy or display attempted; cold boot required\r\n");
        else {
            usb_retry = (same(s, "usb retry8") || same(s, "usb retry8free")) ? 8u : 16u;
            if (same(s, "usb retry8free") || same(s, "usb retry16free"))
                usb_retry |= 256u;
            if (same(s, "usb retrybsp"))
                usb_retry |= 512u;
            raw_text("USB pre-configuration retry requested\r\n");
        }
    }
#if EMMC_ADMA_FAST
    else if (same(s, "perf"))
        perf_show();
    else if (same(s, "perf raw"))
        perf_raw();
#if EMMC_WL_SECTORS
    else if (same(s, "perf write"))
        perf_write_show();
#endif
    else if (same(s, "perf clear"))
        perf_clear();
#endif
    else
        return 0;
    return 1;
}
