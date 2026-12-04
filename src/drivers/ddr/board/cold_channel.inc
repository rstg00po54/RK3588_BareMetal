/* 板卡专用通道初始化。由 native.c 引入以共享经过验证的底层 IO。
 * 仅用于 LPDDR4X 四通道 528/1848MHz 冷启动。
 * helper 编号只留作错误定位，不参与运行时函数选择。
 */
static int board_bus_clock(dfs_native *s, uint64_t header, uint64_t geometry, unsigned enable) {
    if (!header || !geometry || enable > 1)
        return -1;
    uint64_t cru = Q(header + 0x88);
    if (!cru)
        return -1;
    if (enable == 1) {
        W(geometry + 0x34c, R(cru + 0x280));
        W(geometry + 0x350, R(cru + 0x304));
        W(cru + 0x280, 0x03000000u);
        W(cru + 0x304, 0x0fc009c0u);
    } else {
        W(cru + 0x280, R(geometry + 0x34c) | 0xffff0000u);
        W(cru + 0x304, R(geometry + 0x350) | 0xffff0000u);
    }
    return 0;
}
static int board_channel_reset(dfs_native *s, uint64_t reset, unsigned index, unsigned enable) {
    if (!reset || index > 3 || enable > 1)
        return -1;
    unsigned ch = (unsigned)index, sh = 4 * (ch & 1u);
    uint32_t mask = (1u << (7 - sh)) | (1u << (8 - sh)) | (1u << (12 - sh));
    W(reset + 4 * (0x294 + ch + ch / 2), (mask << 16) | (enable ? mask : 0));
    return 0;
}
static int board_refresh_exit(dfs_native *s, uint64_t base) {
    if (!base)
        return -1;
    uint64_t b = base + 0x10000;
    if (wait(s, b + 0xb90, 0x10000u, 0))
        return -2;
    W(b + 0xb8c, R(b + 0xb8c) | 0x10000u);
    return wait(s, b + 0xb90, 0x10000u, 0);
}
static int board_switch_rate(dfs_native *s, uint64_t header, unsigned index, uint64_t type_ptr,
                             unsigned bank, uint32_t rate) {
    if (!header || !type_ptr || index > 3 || bank > 1)
        return -1;
    uint64_t h = header, ch = index, ctl = Q(h + 32 * ch), phycru = Q(h + 32 * ch + 16),
             cru = Q(h + 0x88), grf = Q(h + (ch < 2 ? 0xc8 : 0xd0));
    uint32_t type = R(type_ptr);
    if (!ctl || !phycru || !cru || !grf || (type != 7 && type != 8))
        return -1;
    pll_io io = {s, ar, aw, ad};
    return dfi_pll_switch(&io, ctl, phycru, cru, grf, (uint32_t)ch, type, (uint32_t)bank, s->ref_hz,
                          (uint32_t)rate, R(s->header + 4 * byte(s, s->header + 0xa) + 0xc),
                          s->polls, 1);
}
static int board_pll_rate(dfs_native *s, uint64_t header, unsigned index, unsigned bank,
                          uint32_t rate) {
    if (index > 3 || bank > 1)
        return -1;
    pll_io io = {s, ar, aw, ad};
    uint32_t h = R(s->header + 4 * byte(s, s->header + 0xa) + 0xc);
    return pll_program(&io, Q(header + 32 * index + 0x10), Q(header + 0x88), s->ref_hz,
                       (uint32_t)rate, (uint32_t)bank, h, 1);
}
static int board_electrical(dfs_native *s, uint64_t header, unsigned index, uint64_t geometry,
                            unsigned bank, unsigned mode, unsigned saved) {
    uint32_t r[214];
    if (index > 3 || bank > 3 || mode > 2)
        return -1;
    load(s, geometry, r, 214);
    struct native_channel_io c = {s, Q(header + 32 * index), Q(header + 32 * index + 8)};
    struct electrical_io io = {&c, er, ew};
    int rc =
        electrical_lp4(&io, r, (unsigned)index, (unsigned)bank, (unsigned)mode, (unsigned)saved);
    if (rc)
        return rc;
    store(s, geometry, r, 214);
    return 0;
}
static int board_controller(dfs_native *s, uint64_t h, unsigned ch, uint64_t r, unsigned mode) {
    const uint64_t args[6] = {h, ch, r, mode};
    return cold_controller(s, args);
}
static int board_phy(dfs_native *s, uint64_t h, unsigned ch, uint64_t r, unsigned reset,
                     unsigned flag) {
    if (!h || !r || ch > 3 || reset > 1 || flag > 1)
        return -1;
    uint64_t phy = Q(h + 32 * ch + 8);
    if (!phy || R(Q(r + 0x228) + 0x28) != 8)
        return -1;
    const uint64_t args[6] = {h, ch, r, 0, 0, flag};
    int rc = reset ? compact_phy_reset(s, args) : compact_phy_config(s, args);
    if (rc)
        return rc;
    if (reset)
        W(phy, R(phy) & 0xfcf7ffffu);
    else
        W(phy + 0xa1c, R(phy + 0xa1c) & 0xfffbffffu);
    return 0;
}
static int board_commit(dfs_native *s, uint64_t b) {
    W(b + 0x10c80, 1);
    return wait(s, b + 0x10c84, 1, 1);
}
static __attribute__((noinline, noclone)) void board_rmw(dfs_native *s, uint64_t addr,
                                                         uint32_t mask, uint32_t bits) {
    uint32_t old = R(addr);
    W(addr, (old & mask) | bits);
}
#define RD(a) R(a)
#define WR(a, v) W(a, v)
#define DEL(v) ad(s, v)
#define RMW(a, m, v) board_rmw(s, (a), (m), (v))
#define CHECK(id, expr)                                                                            \
    do {                                                                                           \
        int rc_ = (expr);                                                                          \
        if (rc_) {                                                                                 \
            s->last_failed = (id);                                                                 \
            return -3;                                                                             \
        }                                                                                          \
    } while (0)
static const uint32_t board_maps[2][10] = {{0x3f3f3f19, 0x70707, 0x3f3f, 0x1f000000, 0x0,
                                            0x1f070707, 0x7070707, 0x7070707, 0x7070707, 0x707},
                                           {0x3f3f3f07, 0x70707, 0x3f3f, 0x1f000000, 0x0,
                                            0x1f080808, 0x8080808, 0x8080808, 0x8080808, 0x808}};
#define WAIT(a, m, v)                                                                              \
    do {                                                                                           \
        unsigned k = 0;                                                                            \
        while ((RD(a) & (m)) != (v)) {                                                             \
            if (++k >= polls)                                                                      \
                return -1;                                                                         \
        }                                                                                          \
    } while (0)
static int board_channel_init(dfs_native *s, struct channel_config *q, unsigned polls) {
    if (!q || !polls || q->type != 8 || q->bank || q->h100 || q->mode > 1 ||
        q->freq != (q->mode ? 1848u : 528u))
        return -2;
    for (unsigned ch = 0; ch < 4; ch++)
        if (q->active[ch] != ch || q->row0[ch] < 13 || q->row0[ch] > 18 || q->row1[ch] > 18 ||
            q->ranks[ch] < 1 || q->ranks[ch] > 2)
            return -2;
    CHECK(0xbad8, board_bus_clock(s, q->h, q->r, 1));
    for (unsigned ch = 0; ch < 4; ch++) {
        uint64_t b = q->b[ch], c = b + 0x10000, d = b + 0x20000, a = b + 0x30000,
                 g = q->grf[ch / 2] + 0x130 + 4 * (ch & 1), cr = q->cru[ch] + 0xa00,
                 rs = q->reset + 4 * (0x294 + ch + ch / 2);
        uint32_t mask = 1u << (6 - 4 * (ch & 1)), m2 = (ch & 1) ? 1 : 8;
        CHECK(0x17bc, board_pll_rate(s, q->h, ch, q->bank, 24));
        WR(cr, 0x160016);
        DEL(10);
        WR(cr, 0x100000);
        WR(rs, mask | (mask << 16));
        WR(g, 0x80000);
        WR(cr, 0x40000);
        DEL(5);
        WR(g, 0x80008);
        DEL(5);
        WR(cr, 0x20000);
        CHECK(0x175c, board_channel_reset(s, q->reset, ch, 1));
        DEL(5);
        WR(rs, mask << 16);
        DEL(5);
        WR(g, 0x80000);
        WR(cr, 0x20002);
        CHECK(0x6aac, board_phy(s, q->h, ch, q->r, 1, 0));
        WR(cr, 0x20000);
        WR(g, 0x80008);
        WR(rs, m2 | (m2 << 16));
        DEL(10);
        WR(rs, m2 << 16);
        DEL(50);
        CHECK(0x5e38, board_controller(s, q->h, ch, q->r, q->mode));
        RMW(b + 0xd0c, 0xff00ffe0, ((q->h_e8 & 255) << 16) | (q->h_ec & 31));
        RMW(c + 0x280, ~0u, 0x80000000);
        RMW(d + 4, ~0u, 0x10000);
        RMW(c + 8, ~3u, 0);
        CHECK(0x32a0, board_electrical(s, q->h, ch, q->r, 0, 0, 0));
        unsigned row = (q->row0[ch] == q->row1[ch] && q->ranks[ch] != 1) ? 4 : 0;
        const uint32_t *tab = board_maps[row / 4];
        q->map[ch] = row;
        WR(a + 4, tab[0]);
        for (unsigned i = 1; i < 10; i++)
            WR(a + 8 + 4 * i, tab[i]);
        unsigned mx = q->row0[ch] > q->row1[ch] ? q->row0[ch] : q->row1[ch];
        if (mx > 17) {
            uint32_t x = RD(a + 0x1c), y = RD(a + 0x1c);
            WR(a + 0x1c, (y & 0xe0ffffff) | ((x & 31) << 24));
        }
        for (unsigned i = 18; i > mx; i--)
            RMW(a + 0x1c + ((18 - i) & 4), ~0u, 31u << (((i - 19) & 3) * 8));
        if (q->ranks[ch] == 1)
            RMW(a + 4, ~0u, 0x3f);
        if (q->geom14[ch] && q->row0[ch] > 13)
            WR(a + 0x30, q->row0[ch] - 13);
        CHECK(0x175c, board_channel_reset(s, q->reset, ch, 0));
        RMW(c + 0xb84, ~0u, 2);
        RMW(d + 0x90, ~1u, 0);
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~1u, 0);
        CHECK(0x2730, board_commit(s, b));
        RMW(d + 0x90, ~0u, 1);
        RMW(c + 0xb84, ~2u, 0);
        CHECK(0x6aac, board_phy(s, q->h, ch, q->r, 0, q->mode));
    }
    for (unsigned ch = 0; ch < 4; ch++) {
        uint64_t b = q->b[ch], c = b + 0x10000;
        RMW(q->phy[ch] + 0xb0, ~0x20u, 0);
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~0u, 0x20);
        CHECK(0x2730, board_commit(s, b));
        WAIT(c + 0x514, 1, 1);
    }
    for (unsigned ch = 0; ch < 4; ch++) {
        uint64_t b = q->b[ch], c = b + 0x10000;
        WR(c + 0xc80, 0);
        RMW(c + 0x510, ~0x20u, 0);
        RMW(c + 0x510, ~0u, 1);
        CHECK(0x2730, board_commit(s, b));
    }
    for (unsigned ch = 0; ch < 4; ch++) {
        uint64_t b = q->b[ch], c = b + 0x10000, p = q->phy[ch];
        WAIT(c + 0x14, 7, 1);
        if (!q->h100) {
            uint32_t v = RD(b + 0x508);
            CHECK(0x2290, mrw(s, b, 1, 11, v >> 16));
            CHECK(0x2290, mrw(s, b, 2, 11, (v >> 16) & ~0x70u));
            CHECK(0x2290, mrw(s, b, 3, 12, v & 0xffff));
            v = RD(b + 0x50c);
            if (q->mode)
                CHECK(0x2290, mrw(s, b, 3, 14, v & 0xffff));
            CHECK(0x2290, mrw(s, b, 3, 22, v >> 16));
            RMW(c + 0x280, ~0u, 0x80000000);
            CHECK(0x169c, board_refresh_exit(s, b));
            RMW(c + 0x280, 0x7fffffff, 0);
        }
        RMW(p + 0x3d0, 0xffff0000, 7);
        RMW(p + 0x3c8, 0xfffbfff3, 0x40004);
        RMW(p + 0x3c8, ~0u, 2);
        WAIT(p + 0x3cc, 1, 1);
        RMW(p + 0x3c8, 0xfffbfffd, 0);
        CHECK(0x2944, board_switch_rate(s, q->h, ch, q->r + 0x1b4, q->bank, 2 * q->freq));
    }
    CHECK(0xbad8, board_bus_clock(s, q->h, q->r, 0));
    for (unsigned ch = 0; ch < 4; ch++) {
        uint64_t g = q->grf[ch / 2] + 0x130 + 4 * (ch & 1), p = q->phy[ch];
        WR(g, 0x200020);
        WR(g, 0x100010);
        RMW(p + 0xb0, ~0x60u, q->row_byte1 << 5);
        RMW(p + 0xb0, ~0u, 0x40);
        WAIT(p + 0xb4, 0x40000, 0x40000);
        WR(g, 0x100000);
        WR(g, 0x200000);
    }
    return 0;
}

#undef RD
#undef WR
#undef DEL
#undef RMW
#undef CHECK
#undef WAIT
