#if EMMC_ADMA_FAST
/* 只在完成的 RockUSB 读请求中累计时间；不增加逐请求串口输出。
 * 单核轮询，CBW -> eMMC -> USB IN -> CSW -> 下一个 CBW 串行拥有缓冲。 */
static struct rockusb_read_stats read_perf;
static uint64_t perf_begin, perf_data, perf_csw, perf_dma;
static unsigned perf_bytes, perf_active;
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
