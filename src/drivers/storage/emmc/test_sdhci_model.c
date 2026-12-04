#include "rk3588_sdhci.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

struct model {
    uint8_t regs[256];
    unsigned writes, reset_reads, delays;
    uint32_t completion;
    int stuck_reset;
    unsigned tuning_mode, tuning_cmds;
};
static uint8_t rd8(void *p, uint32_t off) {
    struct model *m = p;
    if (off == 0x2f && !m->stuck_reset && ++m->reset_reads == 2)
        m->regs[off] = 0;
    return m->regs[off];
}
static uint16_t rd16(void *p, uint32_t off) {
    struct model *m = p;
    return (uint16_t)(m->regs[off] | (uint16_t)m->regs[off + 1] << 8);
}
static uint32_t rd32(void *p, uint32_t off) {
    return (uint32_t)rd16(p, off) | (uint32_t)rd16(p, off + 2) << 16;
}
static void put(struct model *m, uint32_t off, uint32_t val, unsigned bytes) {
    for (unsigned i = 0; i < bytes; ++i)
        m->regs[off + i] = (uint8_t)(val >> (8 * i));
}
static void wr8(void *p, uint32_t off, uint8_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, off, v, 1);
}
static void wr16(void *p, uint32_t off, uint16_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, off, v, 2);
    if (off == 0xe) {
        if (v == 0x153a) {
            assert(rd16(m, 4) == 128 && rd16(m, 0xc) == 0x10 && rd32(m, 8) == 0);
            ++m->tuning_cmds;
            if (m->tuning_mode == 1 && m->tuning_cmds == 3)
                put(m, 0x3e, 0x8b, 2);
            if (m->tuning_mode == 3)
                put(m, 0x3e, 0x0b, 2);
            put(m, 0x30, m->tuning_mode == 2 ? 0 : m->tuning_mode == 4 ? 0x00408000u : 0x20, 4);
        } else
            put(m, 0x30, m->completion, 4);
    }
}
static void wr32(void *p, uint32_t off, uint32_t v) {
    struct model *m = p;
    ++m->writes;
    put(m, off, off == 0x30 ? rd32(m, off) & ~v : v, 4);
}
static void delay(void *p, uint32_t us) {
    ((struct model *)p)->delays += us;
}
int main(void) {
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, rd8, rd16, rd32, wr8, wr16, wr32, delay};
    assert(!rk3588_sdhci_reset(&io, 1, 3) && m.delays == 1);
    m.stuck_reset = 1;
    assert(rk3588_sdhci_reset(&io, 2, 3) == -2);
    m = (struct model){.completion = 1};
    put(&m, 0xfe, 0x1234, 2);
    put(&m, 0x40, 0xabcdef01, 4);
    struct rk3588_sdhci_caps caps;
    assert(!rk3588_sdhci_caps(&io, &caps));
    assert(caps.version == 0x1234 && caps.caps == 0xabcdef01);
    struct rk3588_mmc_cmd cmd = {.index = 1, .argument = 0x40ff8080, .response_type = RK_MMC_R3};
    put(&m, 0x10, 0xc0ff8080, 4);
    assert(!rk3588_sdhci_command(&io, &cmd, 4));
    assert(rd16(&m, 0xe) == 0x0102 && cmd.response[0] == 0xc0ff8080);
    cmd = (struct rk3588_mmc_cmd){.index = 2, .response_type = RK_MMC_R2};
    for (unsigned i = 0; i < 16; ++i)
        m.regs[0x10 + i] = (uint8_t)(i + 1);
    assert(!rk3588_sdhci_command(&io, &cmd, 4));
    assert(rd16(&m, 0xe) == 0x0209);
    assert(cmd.response[0] == 0x0f0e0d0c && cmd.response[1] == 0x0b0a0908 &&
           cmd.response[2] == 0x07060504 && cmd.response[3] == 0x03020100);
    m.completion = 3;
    cmd = (struct rk3588_mmc_cmd){.index = 6, .argument = 0x03b90100u, .response_type = RK_MMC_R1B};
    put(&m, 0x10, 0x900, 4);
    assert(!rk3588_sdhci_command(&io, &cmd, 4));
    assert(rd16(&m, 0xe) == 0x061b && rd32(&m, 8) == 0x03b90100u);
    cmd.argument = 0x03b90200u;
    assert(!rk3588_sdhci_command(&io, &cmd, 4));
    unsigned writes = m.writes;
    cmd.argument = 0x03b30100u; /* partition configuration is forbidden */
    assert(rk3588_sdhci_command(&io, &cmd, 4) == -1 && m.writes == writes);
    cmd.index = 24;
    assert(rk3588_sdhci_command(&io, &cmd, 4) == -1 && m.writes == writes);
    cmd = (struct rk3588_mmc_cmd){.index = 13, .response_type = RK_MMC_R1};
    m.completion = 0x18000;
    assert(rk3588_sdhci_command(&io, &cmd, 4) == -3);
    m.completion = 0;
    assert(rk3588_sdhci_command(&io, &cmd, 4) == -2);
    put(&m, 0x24, 1, 4);
    writes = m.writes;
    assert(rk3588_sdhci_command(&io, &cmd, 4) == -2 && m.writes == writes);
    for (unsigned mode = 1; mode <= 5; ++mode) {
        m = (struct model){.tuning_mode = mode};
        put(&m, 0x28, 0x24, 1);
        put(&m, 0x3e, 0x0b, 2);
        put(&m, 0x34, 0x027f003bu, 4);
        unsigned loops;
        int rc = rk3588_sdhci_tune_hs200(&io, 4, &loops);
        assert(rc == (mode == 1 ? 0 : mode == 2 ? -2 : mode == 4 ? -3 : -4));
        assert(loops == (mode == 1 ? 3 : mode == 5 ? 40 : 1));
        assert(rd32(&m, 0x34) == 0x027f003bu && rd16(&m, 0xc) == 0);
        assert((rd16(&m, 0x3e) & 0xc0) == (mode == 1 ? 0x80 : 0));
    }
    puts("RK3588 SDHCI COMMAND + CMD21 MODEL PASS");
    return 0;
}
