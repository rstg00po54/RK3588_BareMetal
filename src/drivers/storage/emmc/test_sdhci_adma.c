#include "rk3588_sdhci.h"
#include <assert.h>
#include <stdio.h>
struct model {
    uint8_t r[256];
    unsigned commands, mode, ext;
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
        assert(r32(p, 8) == 128 && r16(p, 0xc) == 0);
        put(m, 0x10, 0x900, 4);
        put(m, 0x30, 1, 4);
    } else {
        if (m->ext) {
            assert(v == 0x083a && m->commands == 1 && r32(p, 8) == 0);
            assert(r16(p, 4) == 512 && r16(p, 6) == 1 && r16(p, 0xc) == 0x13);
        } else {
            assert(v == 0x123a && m->commands == 2 && r32(p, 8) == 100);
            assert(r16(p, 4) == 512 && r16(p, 6) == 128 && r16(p, 0xc) == 0x33);
        }
        assert(r32(p, 0x58) == 0x02120000 && (r8(p, 0x28) & 0x18) == 0x10);
        put(m, 0x10, m->mode == 3 ? 0x80000900u : 0x900u, 4);
        put(m, 0x30, m->mode == 1 ? 0x02008000u : m->mode == 2 ? 0 : 3, 4);
        put(m, 6, m->mode == 4 ? 1 : 0, 2);
    }
}
static void delay(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
int main(void) {
    uint32_t d[4];
    assert(!rk3588_sdhci_adma_plan(d, 0x02130000, 2));
    assert(d[0] == 0x04000023 && d[1] == 0x02130000 && !d[2] && !d[3]);
    assert(!rk3588_sdhci_adma_plan(d, 0x02130000, 128));
    assert(d[0] == 0x80000021 && d[1] == 0x02130000 && d[2] == 0x80000023 && d[3] == 0x02138000);
    assert(!rk3588_sdhci_adma_plan(d, 0x02150000, 128));
    assert(d[0] == 0x80000021 && d[1] == 0x02150000 && d[2] == 0x80000023 && d[3] == 0x02158000);
    assert(!rk3588_sdhci_adma_plan(d, 0x02150000, 5));
    assert(d[0] == 0x0a000023 && d[1] == 0x02150000 && !d[2] && !d[3]);
    assert(rk3588_sdhci_adma_plan(d, 0x07fffe00, 2) == -1);
    assert(rk3588_sdhci_adma_plan(d, 0xfffffe00, 2) == -1);
    assert(rk3588_sdhci_adma_plan(d, 0x02130001, 2) == -1);
    assert(rk3588_sdhci_adma_plan(d, 0x02130000, 129) == -1);
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, r8, r16, r32, w8, w16, w32, delay};
    uint32_t status;
    for (unsigned mode = 0; mode <= 4; ++mode) {
        m = (struct model){.mode = mode};
        put(&m, 0x40, 0x00080000, 4);
        put(&m, 0x28, 0x24, 1);
        int rc = rk3588_sdhci_adma_read(&io, 100, 128, 0x02120000, &status, 10);
        assert(rc == (mode == 0 ? 0 : mode == 2 ? -2 : mode == 3 ? -4 : -3));
        if (!rc)
            assert(r8(&m, 0x28) == 0x24 && !r16(&m, 0xc));
    }
    for (unsigned mode = 0; mode <= 4; ++mode) {
        m = (struct model){.mode = mode, .ext = 1};
        put(&m, 0x40, 0x00080000, 4);
        put(&m, 0x28, 0x24, 1);
        int rc = rk3588_sdhci_adma_ext_csd(&io, 0x02120000, &status, 10);
        assert(rc == (mode == 0 ? 0 : mode == 2 ? -2 : mode == 3 ? -4 : -3));
        assert(m.commands == 1);
        if (!rc)
            assert(r8(&m, 0x28) == 0x24 && !r16(&m, 0xc));
    }
    m = (struct model){0};
    assert(rk3588_sdhci_adma_read(&io, 100, 128, 0x02120000, &status, 10) == -1 && !m.commands);
    puts("RK3588 SDHCI ADMA2 MODEL PASS");
    return 0;
}
