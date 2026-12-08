#include <stdio.h>
#include "dwc3_ep.h"
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "DWC3 check failed at line %d\n", __LINE__);                           \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
static unsigned n, waits, fail_wait, errors, invalid;
static unsigned offs[8];
static uint32_t vals[8], completion;
static uint32_t rd(unsigned off) {
    if (off == 0xc200u)
        return 0x140u;
    if (off == 0xc82cu)
        return completion;
    invalid = 1;
    return 0;
}
static void wr(unsigned off, uint32_t v) {
    if (n >= 8) {
        invalid = 1;
        return;
    }
    offs[n] = off;
    vals[n++] = v;
}
static int wait_reg(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    if (off != 0xc82cu || mask != 0x400u || want || ms != 50)
        invalid = 1;
    return ++waits != fail_wait;
}
static void error(const char *s, uint64_t v) {
    (void)s;
    if (v != completion)
        invalid = 1;
    ++errors;
}
static void reset(void) {
    n = waits = fail_wait = errors = invalid = 0;
    completion = 0x00060000u;
}
static unsigned syncs;
static void sync_trb(void) { ++syncs; }
int main(void) {
    const struct dwc3_ep_io io = {rd, wr, wait_reg, error};
    uint32_t result = 0;
    reset();
    CHECK(dwc3_ep_command(&io, 0, 2, 6, 1, 2, 3, &result));
    CHECK(!invalid && n == 5 && waits == 2 && result == completion && !errors);
    CHECK(offs[0] == 0xc200 && vals[0] == 0);
    CHECK(offs[1] == 0xc820 && vals[1] == 3);
    CHECK(offs[2] == 0xc824 && vals[2] == 2);
    CHECK(offs[3] == 0xc828 && vals[3] == 1);
    CHECK(offs[4] == 0xc82c && vals[4] == 0x406);
    reset();
    CHECK(dwc3_ep_command(&io, 1, 2, 6, 1, 2, 3, &result) && n == 4 && !invalid);
    reset();
    fail_wait = 1;
    result = 0xabcdef;
    CHECK(!dwc3_ep_command(&io, 0, 2, 6, 1, 2, 3, &result) && n == 1 && result == 0xabcdef &&
          !invalid);
    reset();
    fail_wait = 2;
    CHECK(!dwc3_ep_command(&io, 0, 2, 6, 1, 2, 3, &result) && n == 5 && result == 0xabcdef &&
          !invalid);
    reset();
    completion = 0x1000;
    CHECK(!dwc3_ep_command(&io, 0, 2, 6, 1, 2, 3, &result) && errors == 1 && result == 0xabcdef &&
          !invalid);
    reset();
    CHECK(dwc3_ep_end_transfer(&io, 0, 2, 6));
    CHECK(!invalid && n == 5 && waits == 2 && !errors);
    CHECK(offs[4] == 0xc82c && vals[4] == 0x60c08u);
    CHECK(vals[1] == 0 && vals[2] == 0 && vals[3] == 0);
    reset();
    CHECK(!dwc3_ep_end_transfer(&io, 0, 2, 0) && n == 0);
    CHECK(!dwc3_ep_end_transfer(&io, 0, 2, 128) && n == 0);
    CHECK(!dwc3_ep_end_transfer(&io, 0, 0, 6) && n == 0);
    reset();
    fail_wait = 2;
    CHECK(!dwc3_ep_end_transfer(&io, 0, 2, 6) && n == 5);
    reset();
    completion = 0x1000;
    CHECK(!dwc3_ep_end_transfer(&io, 0, 2, 6) && errors == 1);
    uint32_t trb[6] = {0xa5, 0, 0, 0, 0, 0xa5};
    dwc3_trb_prepare(trb + 1, 0x123456789abcdef0ull, 65536, 1);
    CHECK(trb[1] == 0x9abcdef0u && trb[2] == 0x12345678u && trb[3] == 65536 && trb[4] == 0xc13);
    CHECK(trb[0] == 0xa5 && trb[5] == 0xa5);
    dwc3_trb_prepare(trb + 1, 0x02002240u, 0, 4);
    CHECK(trb[1] == 0x02002240u && trb[2] == 0 && trb[3] == 0 && trb[4] == 0xc43);
    reset();
    syncs = 0;
    result = 0;
    CHECK(dwc3_ep_submit(&io, 0, 2, trb + 1, 0x12345000u, 512, 1, sync_trb, &result));
    CHECK(!invalid && n == 5 && waits == 2 && syncs == 1 && result == completion);
    CHECK(vals[1] == 0 && vals[2] == (uint32_t)(uintptr_t)(trb + 1));
    CHECK(vals[3] == (uint32_t)((uint64_t)(uintptr_t)(trb + 1) >> 32) && vals[4] == 0x406);
    CHECK(trb[1] == 0x12345000u && trb[2] == 0 && trb[3] == 512 && trb[4] == 0xc13);
    puts("DWC3 endpoint model PASS");
    return 0;
}
