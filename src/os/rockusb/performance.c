#include "performance.h"
#include "log.h"
#include "emmc_write_window.h"

#if EMMC_ADMA_FAST
void rockusb_perf_raw(const struct rockusb_read_stats *stats) {
    rockusb_log_val("perf timer hz ", 24000000u);
    rockusb_log_val("perf read requests ", stats->requests);
    rockusb_log_val("perf bytes ", stats->bytes);
    rockusb_log_val("perf dma ticks ", stats->dma);
    rockusb_log_val("perf storage ticks ", stats->storage);
    rockusb_log_val("perf usb in ticks ", stats->usb_in);
    rockusb_log_val("perf csw ticks ", stats->csw);
    rockusb_log_val("perf total ticks ", stats->total);
    rockusb_log_val("perf max dma ticks ", stats->max_dma);
    rockusb_log_val("perf span ticks ", stats->requests ? stats->last - stats->first : 0);
}
static void ms(const char *s, uint64_t t) {
    uint64_t us = t / 24u;
    rockusb_log_msg(s);
    rockusb_log_number(us / 1000u);
    rockusb_log_put('.');
    unsigned frac = (unsigned)(us % 1000u);
    rockusb_log_put('0' + frac / 100u);
    rockusb_log_put('0' + frac / 10u % 10u);
    rockusb_log_put('0' + frac % 10u);
    rockusb_log_msg(" ms\n");
}
void rockusb_perf_show(const struct rockusb_read_stats *stats) {
    rockusb_log_dec("Read requests: ", stats->requests, "");
    rockusb_log_dec("Read bytes: ", stats->bytes, " B");
    ms("eMMC DMA: ", stats->dma);
    ms("Storage total: ", stats->storage);
    ms("USB data IN: ", stats->usb_in);
    ms("USB status (CSW): ", stats->csw);
    ms("Slowest DMA: ", stats->max_dma);
    ms("Request total: ", stats->total);
    ms("Device elapsed: ", stats->requests ? stats->last - stats->first : 0);
}
#if EMMC_WL_SECTORS
void rockusb_perf_write_show(const struct rockusb_write_stats *stats) {
    rockusb_log_dec("Write requests: ", stats->requests, "");
    rockusb_log_dec("Write bytes: ", stats->bytes, " B");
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
    rockusb_log_dec("Reused EXT_CSD checks: ", stats->policy_cached, " requests");
#if EMMC_WL_COMPACT_POLICY
    rockusb_log_dec("CMD23 replaces pre-CMD13: ", stats->policy_cmd23, " requests");
#endif
#endif
    ms("Storage total: ", stats->storage);
    ms("USB status (CSW): ", stats->csw);
    ms("Request total: ", stats->total);
    ms("Device elapsed: ", stats->requests ? stats->last - stats->first : 0);
}
#endif
#endif
