#include "rk3588_sdhci.h"
#include "emmc_write_window.h"
#include <assert.h>
#include <stdio.h>
struct model {
    uint8_t r[256];
    unsigned commands, count, mode;
};
static uint8_t r8(void *p, uint32_t a) {
    return ((struct model *)p)->r[a];
}
static uint16_t r16(void *p, uint32_t a) {
    return (uint16_t)(r8(p, a) | (uint16_t)r8(p, a + 1) << 8);
}
static uint32_t r32(void *p, uint32_t a) {
    return (uint32_t)r16(p, a) | (uint32_t)r16(p, a + 2) << 16;
}
static void put(struct model *m, uint32_t a, uint32_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        m->r[a + i] = (uint8_t)(v >> (8 * i));
}
static void w8(void *p, uint32_t a, uint8_t v) {
    put(p, a, v, 1);
}
static void w32(void *p, uint32_t a, uint32_t v) {
    put(p, a, a == 0x30 ? r32(p, a) & ~v : v, 4);
}
static void w16(void *p, uint32_t a, uint16_t v) {
    struct model *m = p;
    put(m, a, v, 2);
    if (a != 0xe)
        return;
    ++m->commands;
    if (v == 0x171a) {
        assert(m->count > 1 && r32(p, 8) == m->count && !r16(p, 0xc));
        put(m, 0x10, m->mode == 5 ? 0x80000900u : 0x900u, 4);
        put(m, 0x30, 1, 4);
        return;
    }
    assert(v == (m->count == 1 ? 0x183a : 0x193a));
    assert(m->commands == (m->count == 1 ? 1 : 2));
    assert(r16(p, 4) == 512 && r16(p, 6) == m->count && r32(p, 8) == 65536);
    assert(r16(p, 0xc) == (m->count == 1 ? 3 : 0x23));
    assert((r8(p, 0x28) & 0x18) == 0x10 && r32(p, 0x58) == 0x02120000);
    put(m, 0x10, m->mode == 3 ? 0x80000900u : 0x900u, 4);
    put(m, 0x30, m->mode == 1 ? 0x02008000u : m->mode == 2 ? 0 : 3, 4);
    put(m, 6, m->mode == 4 ? 1 : 0, 2);
}
static void delay(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
int main(void) {
    uint32_t d[4], status;
    assert(!rk3588_sdhci_adma_plan(d, 0x02130000, 1));
    assert(d[0] == 0x02000023 && d[1] == 0x02130000 && !d[2] && !d[3]);
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, r8, r16, r32, w8, w16, w32, delay};
    for (unsigned count = 1; count <= 128; ++count) {
        for (unsigned mode = 0; mode <= (count == 1 ? 4u : 5u); ++mode) {
            m = (struct model){.count = count, .mode = mode};
            put(&m, 0x40, 0x00080000, 4);
            put(&m, 0x28, 0x24, 1);
            put(&m, 0x3e, 0x8b, 2);
            int rc = rk3588_sdhci_adma_write(&io, 65536, count, 0x02120000, &status, 10);
            assert(rc == (mode == 0 ? 0 : mode == 2 ? -2 : mode == 3 || mode == 5 ? -4 : -3));
            if (!rc)
                assert(r8(&m, 0x28) == 0x24 && !r16(&m, 0xc));
            if (mode == 5)
                assert(m.commands == 1);
        }
    }
    m = (struct model){0};
    assert(rk3588_sdhci_adma_write(&io, 65536, 4, 0x02120000, &status, 10) == -1 && !m.commands);
    assert(emmc_write_window_ok(65536, 2048, 100000, 65536, 128));
    assert(emmc_write_window_ok(65536, 2048, 100000, 67456, 128));
    assert(!emmc_write_window_ok(65536, 2048, 100000, 67457, 128));
    assert(!emmc_write_window_ok(65536, 2048, 100000, 65535, 1));
    assert(!emmc_write_window_ok(65536, 2048, 100000, 65536, 129));
    assert(!emmc_write_window_ok(65536, 2048, 66000, 65536, 1));
    assert(!emmc_write_window_ok(0xfffffff0u, 32, 0xffffffffu, 0xfffffff0u, 1));
    /* 全用户区窗口仍必须满足卡容量和单次请求上限。 */
    assert(emmc_write_window_ok(0, 61472768u, 61472768u, 0, 1));
    assert(emmc_write_window_ok(0, 61472768u, 61472768u, 61472767u, 1));
    assert(emmc_write_window_ok(0, 61472768u, 61472768u, 61472640u, 128));
    assert(!emmc_write_window_ok(0, 61472768u, 61472768u, 61472767u, 2));
    assert(!emmc_write_window_ok(0, 61472768u, 61472768u, 61472768u, 1));
    assert(!emmc_write_window_ok(0, 61472768u, 61472767u, 0, 1));
    puts("RK3588 SDHCI CMD24/CMD25 WRITE MODEL PASS");
    return 0;
}
