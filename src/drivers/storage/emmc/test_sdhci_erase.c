#include "rk3588_sdhci.h"
#include "emmc_erase_window.h"
#include <assert.h>
#include <stdio.h>
struct model {
    uint8_t r[256];
    unsigned calls, fail;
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
    const unsigned cmd[] = {0x231a, 0x241a, 0x261b, 0x0d1a};
    const uint32_t arg[] = {65536, 67583, 0, 1u << 16};
    unsigned n = m->calls++;
    assert(n < 4 && v == cmd[n] && r32(p, 8) == arg[n] && !r16(p, 0xc));
    put(m, 0x10, m->fail == n + 1 ? 0x08000900u : 0x900u, 4);
    put(m, 0x30, n == 2 ? 3 : 1, 4);
}
static void delay(void *p, uint32_t n) {
    (void)p;
    (void)n;
}
int main(void) {
    assert(emmc_erase_group(1, 2) == 2048 && !emmc_erase_group(0, 2));
    assert(emmc_erase_user_ok(61472768u, 1024, 0, 1024));
    assert(emmc_erase_user_ok(61472768u, 1024, 61471744u, 1024));
    assert(emmc_erase_user_ok(100000u, 3072, 3072, 6144));
    assert(!emmc_erase_user_ok(61472768u, 1024, 1, 1024));
    assert(!emmc_erase_user_ok(61472768u, 1024, 61471744u, 2048));
    assert(!emmc_erase_user_ok(61472768u, 0, 0, 1024));
    assert(emmc_erase_window_ok(65536, 100000, 2048, 65536, 2048));
    assert(emmc_erase_window_ok(0, 100000, 2048, 0, 2048));
    assert(!emmc_erase_window_ok(65537, 100000, 2048, 65537, 2048));
    assert(!emmc_erase_window_ok(65536, 100000, 2048, 65536, 2047));
    assert(!emmc_erase_window_ok(65536, 66000, 2048, 65536, 2048));
    assert(!emmc_erase_window_ok(0, 100000, 65536, 0, 65536));
    assert(emmc_erase_full_ok(61472768u, 1024, 0, 32768));
    assert(emmc_erase_full_ok(61472768u, 1024, 61440000u, 32768));
    assert(!emmc_erase_full_ok(61472768u, 1024, 1, 32768));
    assert(!emmc_erase_full_ok(61472768u, 1024, 61472768u, 1024));
    assert(!emmc_erase_full_ok(61472768u, 1024, 61471744u, 2048));
    assert(!emmc_erase_full_ok(61472768u, 1024, 0, 32769));
    assert(!emmc_erase_full_ok(61472768u, 3072, 0, 32768));
    assert(!emmc_erase_full_ok(61472769u, 1024, 0, 32768));
    struct model m = {0};
    struct rk3588_sdhci_io io = {&m, r8, r16, r32, w8, w16, w32, delay};
    uint32_t status;
    for (unsigned fail = 0; fail <= 4; ++fail) {
        m = (struct model){.fail = fail};
        assert(rk3588_sdhci_erase(&io, 65536, 67583, 1, &status, 10, 10) == (fail ? -4 : 0));
        assert(m.calls == (fail ? fail : 4));
    }
    /* 新增 CMD6 唯一允许参数，其它 byte175 值仍拒绝。 */
    m = (struct model){0};
    struct rk3588_mmc_cmd invalid = {
        .index = 6, .argument = 0x03af0200u, .response_type = RK_MMC_R1B};
    assert(rk3588_sdhci_command(&io, &invalid, 10) == -1 && !m.calls);
    m = (struct model){0};
    assert(rk3588_sdhci_erase(&io, 67583, 65536, 1, &status, 10, 10) == -1 && !m.calls);
    puts("RK3588 SDHCI CMD35/CMD36/CMD38 ERASE MODEL PASS");
    return 0;
}
