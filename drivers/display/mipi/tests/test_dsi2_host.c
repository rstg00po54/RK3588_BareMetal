#include <assert.h>
#include "dsi2_host.h"
struct fake
{
    uint32_t r[0x500 / 4], headers[16], payload[16];
    unsigned nh, np, elapsed;
    int apb, phy, respond, stuck, mode_stuck;
};
static int read_reg(void *p, uint16_t off, uint32_t *v)
{
    struct fake *f = p;
    *v = f->r[off / 4];
    if (off == 0x20 && f->stuck)
        *v |= 1u << 16;
    if (off == 0x2c8)
        f->r[0x20 / 4] &= ~(1u << 18);
    return 0;
}
static int write_reg(void *p, uint16_t off, uint32_t v)
{
    struct fake *f = p;
    f->r[off / 4] = v;
    if (off == 0x18 && !f->mode_stuck)
        f->r[0x1c / 4] = v;
    if (off == 0x2c4)
        f->payload[f->np++] = v;
    if (off == 0x2c0)
    {
        f->headers[f->nh++] = v;
        if ((v & 0x3f) == 6 && f->respond)
        {
            f->r[0x20 / 4] |= 1u << 18;
            f->r[0x2c8 / 4] = 0x00341222;
        }
    }
    return 0;
}
static void delay(void *p, unsigned us)
{
    ((struct fake *)p)->elapsed += us;
}
static int reset(void *p, int a)
{
    ((struct fake *)p)->apb = a;
    return 0;
}
static int power(void *p, int a)
{
    ((struct fake *)p)->phy = a;
    return 0;
}
int main(void)
{
    struct fake f = {0};
    struct dsi2_io io = {&f, read_reg, write_reg, delay, reset, power};
    struct dsi2_host h = {0};
    const struct dsi2_uboot_config c = {4,     0,      80000000, 120000000, 960000000, 60000,
                                        65000, 100000, 80000,    100000,    1};
    assert(dsi2_host_start(&h, &io, &c, 0) == 0 && h.ready && f.phy && !f.apb);
    assert(f.r[0x100 / 4] == 0x130 && f.r[0x104 / 4] == 0x201 && f.elapsed == 120);
    const uint8_t malformed[] = {0x05, 0, 1, 0x11, 0x39, 0, 5, 0x29};
    assert(dsi2_panel_sequence(&h, malformed, sizeof malformed, 1) < 0 && f.nh == 0);
    const uint8_t seq[] = {0x05, 120, 1, 0x11, 0x39, 0, 5, 0xb0, 1, 2, 3, 4, 0x05, 20, 1, 0x29};
    assert(dsi2_panel_sequence(&h, seq, sizeof seq, 1) == 0 && f.nh == 3 && f.np == 2);
    assert(f.headers[0] == 0x01001105 && f.headers[1] == 0x01000539 && f.headers[2] == 0x01002905);
    assert(f.payload[0] == 0x030201b0 && f.payload[1] == 4 && f.elapsed == 140120);
    uint8_t out[2] = {0};
    f.respond = 1;
    assert(dsi2_dcs_read(&h, 0x0a, out, sizeof out, 100) == 2 && out[0] == 0x12 && out[1] == 0x34);
    assert(f.headers[3] == 0x01000237 && f.headers[4] == 0x01000a06);
    f.stuck = 1;
    const uint8_t cmd = 0x11;
    assert(dsi2_write(&h, 0x05, 1, &cmd, 1) == -3 && !h.ready && f.nh == 5);
    assert(dsi2_host_stop(&h) == 0 && !f.phy);
    f = (struct fake){0};
    f.mode_stuck = 1;
    assert(dsi2_host_start(&h, &io, &c, 0) == -3 && !h.ready && !f.phy && f.elapsed == 20120);
    return 0;
}
