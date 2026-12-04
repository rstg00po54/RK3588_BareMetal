#ifndef ROCKUSB_PERFORMANCE_H
#define ROCKUSB_PERFORMANCE_H
#include <stdint.h>

struct rockusb_read_stats {
    uint64_t requests, bytes, dma, storage, usb_in, csw, total;
    uint64_t first, last, max_dma;
};
struct rockusb_write_stats {
    uint64_t requests, bytes, usb_out, prepare, program, ready, verify, storage, csw, total, first,
        last;
    uint64_t fill, readback, compare, policy_cached, policy, descriptor;
    uint64_t fresh_policy, cached_policy, ext_prepare, ext_dma, ext_compare;
    uint64_t policy_status, policy_cmd23, timing_reset, max_policy;
};

void rockusb_perf_raw(const struct rockusb_read_stats *stats);
void rockusb_perf_show(const struct rockusb_read_stats *stats);
void rockusb_perf_write_show(const struct rockusb_write_stats *stats);
#endif
