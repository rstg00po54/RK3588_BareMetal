// SPDX-License-Identifier: GPL-2.0-or-later
/* Based on Rockchip U-Boot display register sequence,
 * (C) Copyright 2008-2017 Fuzhou Rockchip Electronics Co., Ltd.
 * See docs/stage05_uboot.md and docs/stage06.md. */
#include "dsi2_host.h"
#include "dsi2_core.h"
enum
{
    PWR = 0xc,
    RST = 0x10,
    MODE = 0x18,
    MODE_ST = 0x1c,
    CORE = 0x20,
    MANUAL = 0x24,
    PHY_MODE = 0x100,
    PHY_CLK = 0x104,
    LP2HS = 0x10c,
    HS2LP = 0x114,
    IPI_RATIO = 0x134,
    SYS_RATIO = 0x13c,
    GENERAL = 0x200,
    VCID = 0x204,
    VID = 0x20c,
    LPDT = 1u << 20
};
static int wr(const struct dsi2_io *io, uint16_t r, uint32_t v)
{
    return io->write(io->ctx, r, v) ? -2 : 0;
}
static int rd(const struct dsi2_io *io, uint16_t r, uint32_t *v)
{
    return io->read(io->ctx, r, v) ? -2 : 0;
}
static int upd(const struct dsi2_io *io, uint16_t r, uint32_t m, uint32_t v)
{
    uint32_t old;
    if (rd(io, r, &old))
        return -2;
    return wr(io, r, (old & ~m) | (v & m));
}
static int poll(const struct dsi2_io *io, uint16_t reg, uint32_t mask, uint32_t want, unsigned us)
{
    uint32_t v;
    for (unsigned i = 0;; i++)
    {
        if (rd(io, reg, &v))
            return -2;
        if ((v & mask) == want)
            return 0;
        if (i == us)
            return -3;
        io->delay_us(io->ctx, 1);
    }
}
int dsi2_host_stop(struct dsi2_host *h)
{
    if (!h || !h->io)
        return -1;
    const struct dsi2_io *io = h->io;
    h->ready = 0;
    int bad = wr(io, PWR, 0) != 0;
    if (io->phy_power(io->ctx, 0))
        bad = 1;
    if (wr(io, RST, 0))
        bad = 1;
    return bad ? -4 : 0;
}
int dsi2_host_start(struct dsi2_host *h, const struct dsi2_io *io,
                    const struct dsi2_uboot_config *c, int nc)
{
    struct dsi2_uboot_plan p;
    if (!h || !io || !io->read || !io->write || !io->delay_us || !io->apb_reset || !io->phy_power ||
        dsi2_uboot_manual_plan(c, &p))
        return -1;
    *h = (struct dsi2_host){io, c->vc, 0, !!nc};
    if (io->apb_reset(io->ctx, 1))
        return -2;
    io->delay_us(io->ctx, 20);
    if (io->apb_reset(io->ctx, 0))
        return -2;
    int rc = -2;
    if (wr(io, RST, 0))
        goto fail;
    io->delay_us(io->ctx, 100);
    if (wr(io, RST, 7) || wr(io, PWR, 0) || wr(io, MANUAL, 1) || wr(io, PHY_MODE, p.phy_mode) ||
        wr(io, PHY_CLK, p.phy_clk) || wr(io, IPI_RATIO, p.ipi_ratio) ||
        wr(io, SYS_RATIO, p.sys_ratio) || wr(io, LP2HS, p.lp2hs) || wr(io, HS2LP, p.hs2lp) ||
        wr(io, GENERAL, p.general) || wr(io, VCID, p.vcid))
        goto fail;
    for (unsigned r = 0x404; r <= 0x464; r += 0x10)
        if (wr(io, (uint16_t)r, 0))
            goto fail;
    if (io->phy_power(io->ctx, 1) || wr(io, PWR, 1) || wr(io, MODE, 2))
        goto fail;
    rc = poll(io, MODE_ST, UINT32_MAX, 2, 20000);
    if (rc)
        goto fail;
    h->ready = 1;
    return 0;
fail:
    return dsi2_host_stop(h) ? -4 : rc;
}
/* Restrict packet types and lengths to supported MIPI commands.
 * 255-byte bound matches Rockchip panel sequence; FIFO depth still needs board verification. */
static int packet(uint8_t t, const uint8_t *d, size_t n, unsigned vc, int lp, struct dsi2_packet *p)
{
    if (n > 255 || (!d && n) || vc > 3)
        return -1;
    int lng = 0;
    size_t expected = 0;
    switch (t)
    {
        case 0x03:
            expected = 0;
            break;
        case 0x13:
        case 0x05:
        case 0x06:
            expected = 1;
            break;
        case 0x23:
        case 0x15:
        case 0x37:
            expected = 2;
            break;
        case 0x29:
        case 0x39:
            lng = 1;
            if (!n)
                return -1;
            break;
        default:
            return -1;
    }
    if (!lng && n != expected)
        return -1;
    uint32_t fields = lng ? (uint32_t)n : dsi2_payload_word(d, n);
    *p = (struct dsi2_packet){t | (vc << 6) | (fields << 8) | (lp ? DSI2_LP_CMD : 0), lng ? d : 0,
                              lng ? n : 0};
    return 0;
}
static int transfer(struct dsi2_host *h, const struct dsi2_packet *p, int lp)
{
    const struct dsi2_io *io = h->io;
    int rc = poll(io, CORE, DSI2_CRI_BUSY | DSI2_CRI_FIFO_NONEMPTY, 0, 1000);
    if (rc)
        goto fail;
    if (upd(io, PHY_CLK, 1, h->noncontinuous ? 1 : 0) || upd(io, VID, LPDT, lp ? LPDT : 0))
    {
        rc = -2;
        goto fail;
    }
    for (size_t i = 0; i < p->payload_len; i += 4)
        if (wr(io, DSI2_CRI_TX_PLD, dsi2_payload_word(p->payload + i, p->payload_len - i)))
        {
            rc = -2;
            goto fail;
        }
    if (wr(io, DSI2_CRI_TX_HDR, p->header))
    {
        rc = -2;
        goto fail;
    }
    rc = poll(io, CORE, DSI2_CRI_BUSY | DSI2_CRI_FIFO_NONEMPTY, 0, 1000);
    if (!rc)
        return 0;
fail:
    h->ready = 0;
    return rc;
}
int dsi2_write(struct dsi2_host *h, uint8_t t, int lp, const uint8_t *d, size_t n)
{
    struct dsi2_packet p;
    if (!h || !h->ready || t == 0x06 || packet(t, d, n, h->vc, lp, &p))
        return -1;
    return transfer(h, &p, lp);
}
int dsi2_dcs_read(struct dsi2_host *h, uint8_t cmd, uint8_t *out, size_t cap, unsigned timeout)
{
    struct dsi2_packet p;
    uint32_t v;
    int rc;
    if (!h || !h->ready || !out || !cap || cap > 255 || !timeout || timeout > 1000000)
        return -1;
    const struct dsi2_io *io = h->io;
    if (rd(io, CORE, &v))
    {
        rc = -2;
        goto fail;
    }
    if (v & DSI2_CRI_RX_AVAILABLE)
    {
        rc = -5;
        goto fail;
    }
    uint8_t max_size[2] = {(uint8_t)cap, 0};
    rc = dsi2_write(h, 0x37, 1, max_size, 2);
    if (rc)
        return rc;
    if (packet(0x06, &cmd, 1, h->vc, 1, &p))
        return -1;
    rc = transfer(h, &p, 1);
    if (rc)
        return rc;
    rc = poll(io, CORE, DSI2_CRI_RX_AVAILABLE, DSI2_CRI_RX_AVAILABLE, timeout);
    if (rc)
        goto fail;
    if (rd(io, DSI2_CRI_RX_HDR, &v))
    {
        rc = -2;
        goto fail;
    }
    uint8_t t = (uint8_t)(v & 0x3f);
    if (((v >> 6) & 3) != h->vc)
    {
        rc = -5;
        goto fail;
    }
    if (t == 0x21 || t == 0x22)
    {
        size_t n = t == 0x21 ? 1 : 2;
        if (n > cap)
        {
            rc = -5;
            goto fail;
        }
        for (size_t i = 0; i < n; i++)
            out[i] = (uint8_t)(v >> (8 * (i + 1)));
        return (int)n;
    }
    if (t != 0x1c)
    {
        rc = -5;
        goto fail;
    } /* includes ACK/error report */
    size_t n = (v >> 8) & 0xffff;
    if (!n || n > cap)
    {
        rc = -5;
        goto fail;
    }
    for (size_t i = 0; i < n; i += 4)
    {
        if (rd(io, DSI2_CRI_RX_PLD, &v))
        {
            rc = -2;
            goto fail;
        }
        for (size_t j = 0; j < 4 && i + j < n; j++)
            out[i + j] = (uint8_t)(v >> (8 * j));
    }
    return (int)n;
fail:
    h->ready = 0;
    return rc;
}
int dsi2_panel_sequence(struct dsi2_host *h, const uint8_t *s, size_t n, int lp)
{
    struct dsi2_packet p;
    if (!h || !h->ready || (!s && n))
        return -1;
    for (size_t i = 0; i < n;)
    {
        if (n - i < 3 || s[i + 2] > n - i - 3)
            return -1;
        uint8_t t = s[i];
        size_t len = s[i + 2];
        if (t == 0x06 || t == 0x37 || packet(t, s + i + 3, len, h->vc, lp, &p))
            return -1;
        i += 3 + len;
    }
    for (size_t i = 0; i < n;)
    {
        uint8_t t = s[i], ms = s[i + 1], len = s[i + 2];
        int rc = dsi2_write(h, t, lp, s + i + 3, len);
        if (rc)
            return rc;
        if (ms)
            h->io->delay_us(h->io->ctx, (unsigned)ms * 1000);
        i += 3 + len;
    }
    return 0;
}
