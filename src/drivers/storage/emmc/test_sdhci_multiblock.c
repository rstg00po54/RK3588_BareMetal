#include "rk3588_sdhci.h"
#include <assert.h>
#include <stdio.h>

struct model {
    uint8_t reg[256];
    unsigned count, words, writes, mode, preset, commands;
};
static uint8_t r8(void *p, uint32_t a) {
    return ((struct model *)p)->reg[a];
}
static uint16_t r16(void *p, uint32_t a) {
    return (uint16_t)(r8(p, a) | (uint16_t)r8(p, a + 1) << 8);
}
static void put(struct model *m, uint32_t a, uint32_t v, unsigned n) {
    for (unsigned i = 0; i < n; ++i)
        m->reg[a + i] = (uint8_t)(v >> (8 * i));
}
static uint32_t r32(void *p, uint32_t a) {
    struct model *m = p;
    if (a == 0x20) {
        assert(m->words < m->count * 128);
        unsigned w = m->words++;
        if (m->words % 128 == 0) {
            unsigned left = m->count - m->words / 128;
            put(m, 6, left, 2);
            put(m, 0x30, left ? 0x20u : 2u, 4);
            if (m->mode == 8 && left)
                put(m, 0x30, 0x00408000u, 4);
            if (!left) {
                put(m, 0x24, 0, 4);
                if (m->mode == 2)
                    put(m, 0x3c, 2, 2);
                if (m->mode == 3)
                    put(m, 0x30, 0x01008002u, 4);
            }
        }
        return 0x12340000u + w;
    }
    return (uint32_t)r16(p, a) | (uint32_t)r16(p, a + 2) << 16;
}
static void w8(void *p, uint32_t a, uint8_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, a, v, 1);
}
static void w16(void *p, uint32_t a, uint16_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, a, v, 2);
    if (a == 0xe) {
        ++m->commands;
        if (v == 0x171a) {
            assert(r16(p, 0xc) == 0);
            m->preset = r32(p, 8);
            assert(m->preset >= 2 && m->preset <= RK3588_SDHCI_PIO_MAX_BLOCKS);
            put(m, 0x10, m->mode == 6 ? 0x80000900u : 0x900, 4);
            put(m, 0x30, m->mode == 7 ? 0 : 1, 4);
            return;
        }
        assert(m->commands == 2 && v == 0x123a && r16(p, 4) == 512 && r16(p, 0xc) == 0x32);
        assert(r16(p, 6) == m->preset);
        assert(r32(p, 8) == 100);
        m->count = r16(p, 6);
        put(m, 0x10, m->mode == 4 ? 0x80000900u : 0x900, 4);
        put(m, 0x24, (m->mode == 1 || m->mode == 5) ? 2 : 0x802, 4);
        put(m, 0x30, m->mode == 1 ? 3 : m->mode == 5 ? 0 : 0x21, 4);
    }
}
static void w32(void *p, uint32_t a, uint32_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, a, a == 0x30 ? r32(p, a) & ~v : v, 4);
}
static void delay(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
int main(void) {
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, r8, r16, r32, w8, w16, w32, delay};
    static uint8_t buf[4 * 512 + 2];
    uint32_t status;
    unsigned done;
    buf[0] = 0xa5;
    buf[sizeof(buf) - 1] = 0x5a;
    assert(!rk3588_sdhci_read_blocks(&io, 100, 4, buf + 1, &status, 1000, &done));
    assert(m.words == 4 * 128 && status == 0x900 && m.commands == 2 && done == 4);
    for (unsigned w = 0; w < m.words; ++w) {
        uint32_t v = 0x12340000u + w;
        for (unsigned j = 0; j < 4; ++j)
            assert(buf[1 + 4 * w + j] == (uint8_t)(v >> (8 * j)));
    }
    assert(buf[0] == 0xa5 && buf[sizeof(buf) - 1] == 0x5a);
    unsigned writes = m.writes;
    assert(rk3588_sdhci_read_blocks(&io, 100, 1, buf, &status, 10, &done) == -1);
    assert(rk3588_sdhci_read_blocks(&io, 100, 5, buf, &status, 10, &done) == -1);
    assert(rk3588_sdhci_read_blocks(&io, UINT32_MAX, 2, buf, &status, 10, &done) == -1);
    assert(m.writes == writes);
    for (unsigned mode = 1; mode <= 8; ++mode) {
        m = (struct model){.mode = mode};
        int rc = rk3588_sdhci_read_blocks(&io, 100, 2, buf, &status, 10, &done);
        assert(rc == ((mode == 4 || mode == 6) ? -4 : (mode == 5 || mode == 7) ? -2 : -3));
        if (mode == 1 || (mode >= 4 && mode <= 7))
            assert(!m.words);
        if (mode == 8)
            assert(done == 1 && m.words == 128);
        if (mode == 6 || mode == 7)
            assert(m.commands == 1);
    }
    puts("RK3588 SDHCI CMD23 + CMD18 MODEL PASS");
    return 0;
}
