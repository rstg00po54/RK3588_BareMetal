#if EMMC_ADMA_FAST
/* 只在完成的 RockUSB 读请求中累计时间；不增加逐请求串口输出。
 * 单核轮询，CBW -> eMMC -> USB IN -> CSW -> 下一个 CBW 串行拥有缓冲。 */
static struct {
    uint64_t requests, bytes, dma, storage, usb_in, csw, total;
    uint64_t first, last, max_dma;
} read_perf;
static uint64_t perf_begin, perf_data, perf_csw, perf_dma;
static unsigned perf_bytes, perf_active;
static void perf_raw(void) {
    val("perf timer hz ", 24000000u);
    val("perf read requests ", read_perf.requests);
    val("perf bytes ", read_perf.bytes);
    val("perf dma ticks ", read_perf.dma);
    val("perf storage ticks ", read_perf.storage);
    val("perf usb in ticks ", read_perf.usb_in);
    val("perf csw ticks ", read_perf.csw);
    val("perf total ticks ", read_perf.total);
    val("perf max dma ticks ", read_perf.max_dma);
    val("perf span ticks ", read_perf.requests ? read_perf.last - read_perf.first : 0);
}
static void ms(const char *s, uint64_t t) {
    uint64_t us = t / 24u;
    msg(s); number(us / 1000u); put('.');
    unsigned frac = (unsigned)(us % 1000u);
    put('0' + frac / 100u); put('0' + frac / 10u % 10u); put('0' + frac % 10u);
    msg(" ms\n");
}
static void perf_show(void) {
    dec("Read requests: ", read_perf.requests, "");
    dec("Read bytes: ", read_perf.bytes, " B");
    ms("eMMC DMA: ", read_perf.dma);
    ms("Storage total: ", read_perf.storage);
    ms("USB data IN: ", read_perf.usb_in);
    ms("USB status (CSW): ", read_perf.csw);
    ms("Slowest DMA: ", read_perf.max_dma);
    ms("Request total: ", read_perf.total);
    ms("Device elapsed: ", read_perf.requests ? read_perf.last - read_perf.first : 0);
}
#if EMMC_WL_SECTORS
static void perf_write_show(void) {
    dec("Write requests: ", write_perf.requests, "");
    dec("Write bytes: ", write_perf.bytes, " B");
    ms("USB data OUT: ", write_perf.usb_out);
    ms("Prepare: ", write_perf.prepare);
    ms("  Card policy checks: ", write_perf.policy);
    ms("    Fresh policy: ", write_perf.fresh_policy);
    ms("    Cached policy: ", write_perf.cached_policy);
    ms("    EXT_CSD transfer: ", write_perf.ext_dma);
#if EMMC_WL_DMA_EXT_CSD
    ms("    EXT_CSD buffer/descriptor: ", write_perf.ext_prepare);
    ms("    EXT_CSD field checks: ", write_perf.ext_compare);
#endif
    ms("    CMD13 pre-check: ", write_perf.policy_status);
    ms("    Slowest policy check: ", write_perf.max_policy);
    ms("  Timing reset (outside prepare): ", write_perf.timing_reset);
    ms("  DMA descriptor setup: ", write_perf.descriptor);
    ms("eMMC program (DMA + busy): ", write_perf.program);
    ms("Card ready check: ", write_perf.ready);
    ms("Readback verification: ", write_perf.verify);
#if EMMC_WL_FAST_VERIFY
    ms("  Buffer preparation: ", write_perf.fill);
    ms("  Readback DMA + status: ", write_perf.readback);
    ms("  Memory comparison: ", write_perf.compare);
#endif
#if EMMC_WL_TUNED_VERIFY
    dec("Reused EXT_CSD checks: ", write_perf.policy_cached, " requests");
#if EMMC_WL_COMPACT_POLICY
    dec("CMD23 replaces pre-CMD13: ", write_perf.policy_cmd23, " requests");
#endif
#endif
    ms("Storage total: ", write_perf.storage);
    ms("USB status (CSW): ", write_perf.csw);
    ms("Request total: ", write_perf.total);
    ms("Device elapsed: ", write_perf.requests ? write_perf.last - write_perf.first : 0);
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
