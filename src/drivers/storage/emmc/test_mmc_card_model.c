#include "rk3588_mmc_card.h"
#include <assert.h>
#include <stdio.h>

struct model {
    uint8_t reg[256], ext[512];
    unsigned words, ncmd, delays, cmd1_count;
    uint8_t sequence[32];
    int fail_data;
};
static uint8_t rd8(void *p, uint32_t off) {
    return ((struct model *)p)->reg[off];
}
static uint16_t rd16(void *p, uint32_t off) {
    return (uint16_t)(rd8(p, off) | (uint16_t)rd8(p, off + 1) << 8);
}
static uint32_t rd32(void *p, uint32_t off) {
    struct model *m = p;
    if (off == 0x20) {
        assert(m->words < 128);
        uint32_t v = 0;
        for (unsigned i = 0; i < 4; ++i)
            v |= (uint32_t)m->ext[4 * m->words + i] << (8 * i);
        ++m->words;
        return v;
    }
    return (uint32_t)rd16(p, off) | (uint32_t)rd16(p, off + 2) << 16;
}
static void put(struct model *m, uint32_t off, uint32_t val, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i)
        m->reg[off + i] = (uint8_t)(val >> (8 * i));
}
static void wr8(void *p, uint32_t off, uint8_t val) {
    put(p, off, val, 1);
}
static void wr32(void *p, uint32_t off, uint32_t val) {
    put(p, off, off == 0x30 ? rd32(p, off) & ~val : val, 4);
}
static void wr16(void *p, uint32_t off, uint16_t val) {
    struct model *m = p;
    put(m, off, val, 2);
    if (off != 0xe)
        return;
    unsigned cmd = val >> 8;
    assert(m->ncmd < sizeof m->sequence);
    m->sequence[m->ncmd++] = (uint8_t)cmd;
    uint32_t irq = 1, rsp = 0;
    switch (cmd) {
        case 1:
            rsp = (++m->cmd1_count == 1) ? 0x40ff8080u : 0xc0ff8080u;
            break;
        case 7:
            irq = 3;
            break;
        case 13:
            rsp = 0x900;
            break;
        case 8:
            assert(val == 0x083a && rd16(m, 4) == 512 && rd16(m, 6) == 1);
            assert(rd16(m, 0xc) == 0x10 && rd32(m, 8) == 0);
            irq = m->fail_data ? 0x208000u : 0x23u;
            rsp = 0x900;
            break;
        case 0:
        case 2:
        case 3:
        case 9:
            break;
        default:
            assert(0);
    }
    put(m, 0x10, rsp, 4);
    put(m, 0x30, irq, 4);
}
static void delay(void *p, uint32_t us) {
    ((struct model *)p)->delays += us;
}
int main(void) {
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, rd8, rd16, rd32, wr8, wr16, wr32, delay};
    m.ext[192] = 8;
    m.ext[196] = 0x57;
    m.ext[226] = 8;
    uint32_t sectors = 61472768u;
    for (unsigned i = 0; i < 4; ++i)
        m.ext[212 + i] = (uint8_t)(sectors >> (8 * i));
    struct rk3588_mmc_card card;
    assert(!rk3588_mmc_identify(&io, &card, 8, 8));
    assert(card.stage == RK_CARD_COMPLETE && m.words == 128);
    assert(card.sectors == sectors && card.capacity_bytes == (uint64_t)sectors * 512);
    assert(card.boot_partition_bytes == 1048576 && card.ext_csd_rev == 8);
    static const uint8_t expected[] = {0, 1, 1, 2, 3, 9, 7, 13, 8};
    assert(m.ncmd == sizeof expected);
    for (unsigned i = 0; i < sizeof expected; ++i)
        assert(m.sequence[i] == expected[i]);
    m = (struct model){.fail_data = 1};
    assert(rk3588_mmc_identify(&io, &card, 8, 8) == -3);
    assert(card.stage == RK_CARD_EXT_CSD && !card.sectors && !m.words);
    m = (struct model){0};
    assert(rk3588_mmc_identify(&io, &card, 8, 1) == -2);
    assert(card.stage == RK_CARD_OCR && m.ncmd == 2);
    puts("RK3588 eMMC IDENTIFY MODEL PASS");
    return 0;
}
