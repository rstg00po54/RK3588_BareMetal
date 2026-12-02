#include "internal.h"

/* sram_boot */
static const uint8_t header_data[] = {
#include "sram_header.inc"
};
_Static_assert(sizeof(header_data) == 0x194, "table length");
_Static_assert(SRAM_H_OFF >= 0x3438 && SRAM_H_OFF + 0x108 <= SRAM_R_OFF, "H overlap");
_Static_assert(SRAM_R_OFF + 0x358 <= SRAM_P_OFF && SRAM_P_OFF + 148 <= SRAM_T_OFF &&
                   SRAM_T_OFF + 684 <= SRAM_WORK_SIZE,
               "workspace overlap");
#define W(a, v) s->base->write(s->base->ctx, (a), (v))
#define R(a) s->base->read(s->base->ctx, (a))
#define Q(a) s->base->read64(s->base->ctx, (a))
static void qwrite(dfs_native *s, uint64_t a, uint64_t v) {
    W(a, (uint32_t)v);
    W(a + 4, (uint32_t)(v >> 32));
}
int sram_workspace_prepare(dfs_native *s, uint64_t w, unsigned size) {
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !w || (w & 15) ||
        size < SRAM_WORK_SIZE || w > UINT64_MAX - SRAM_WORK_SIZE)
        return -1;
    for (unsigned i = 0; i < SRAM_WORK_SIZE; i += 4)
        W(w + i, 0);
    for (unsigned i = 0; i < sizeof(header_data); i += 4) {
        uint32_t v = 0;
        for (unsigned j = 0; j < 4; j++)
            v |= (uint32_t)header_data[i + j] << (j * 8);
        W(w + i, v);
    }
    s->header = w;
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF, p = w + SRAM_P_OFF, t = w + SRAM_T_OFF;
    /* Old pointer table location is header-relative; replace vendor absolute pointers. */
    qwrite(s, w + 0x1040, h);
    qwrite(s, w + 0x1048, r);
    qwrite(s, w + 0x0ff8, p);
    qwrite(s, w + 0x1018, t);
    if (main_platform_descriptor(s, h))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        W(h + 0xd8 + 4 * i, i);
    /* Other flags intentionally zero: experimental narrow model, not full vendor setup. */
    return 0;
}
int sram_workspace_preflight(dfs_native *s, uint64_t w, unsigned type) {
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || s->header != w ||
        (type != 7 && type != 8) || !w || w > UINT64_MAX - SRAM_WORK_SIZE)
        return -1;
    uint64_t h = w + SRAM_H_OFF, r = w + SRAM_R_OFF, p = w + SRAM_P_OFF, t = w + SRAM_T_OFF;
    if (R(w) != 0x12345678 || Q(w + 0x1040) != h || Q(w + 0x1048) != r || Q(w + 0xff8) != p ||
        Q(w + 0x1018) != t || R(w + 0x3434) != 0)
        return -1;
    for (unsigned i = 0; i < 4; i++)
        if (R(h + 0xd8 + 4 * i) != i || Q(h + 32 * i) != 0xf7000000ull + 0x1000000ull * i ||
            Q(h + 32 * i + 8) != 0xfe0c0000ull + 0x10000ull * i)
            return -1;
#ifdef SRAM_SLOT_SELFTEST
    /* Same 6dc4 LP4 adapter without retaining the general MMIO dispatcher. */
    uint32_t rr[214], pp[37], tt[171];
    for (unsigned i = 0; i < 214; i++)
        rr[i] = R(r + 4 * i);
    int rc = params_lp4(rr, pp, tt, 528, type, 0);
    if (!rc) {
        rr[0x228 / 4] = (uint32_t)p;
        rr[0x22c / 4] = (uint32_t)(p >> 32);
        rr[0x230 / 4] = (uint32_t)t;
        rr[0x234 / 4] = (uint32_t)(t >> 32);
        for (unsigned i = 0; i < 214; i++)
            W(r + 4 * i, rr[i]);
        for (unsigned i = 0; i < 37; i++)
            W(p + 4 * i, pp[i]);
        for (unsigned i = 0; i < 171; i++)
            W(t + 4 * i, tt[i]);
    }
#else
    uint64_t a[6] = {r, p, t, 528, type, 0}, out;
    int rc = dfs_native_call(s, 0x6dc4, a, &out);
#endif
    if (rc)
        return rc;
    if (Q(r + 0x228) != p || Q(r + 0x230) != t || R(r + 0x1b0) != 528 || R(r + 0x1b4) != type)
        return -2;
    return 0;
}
__attribute__((section(".text.sram_model_cold"))) int
sram_model_cold(dfs_native *s, uint64_t w, unsigned size, unsigned type, main_mapped_result *res) {
    if (!res || (type != 7 && type != 8))
        return -1;
    *res = (main_mapped_result){0};
    int rc = sram_workspace_prepare(s, w, size);
    if (rc)
        return rc;
    if ((rc = sram_workspace_preflight(s, w, type)))
        return rc;
    if ((rc = main_platform_handshake(s, w + SRAM_H_OFF)))
        return rc;
    return main_cold_mapped_native(s, w + SRAM_H_OFF, w + SRAM_R_OFF, w + SRAM_P_OFF,
                                   w + SRAM_T_OFF, type, res);
}
#undef W
#undef R
#undef Q

/* main_second */
#define RD(a) m->read(m->ctx, (a))
#define QD(a) m->read64(m->ctx, (a))
#define WR(a, v) m->write(m->ctx, (a), (v))
#define DO(fn, ...)                                                                                \
    do {                                                                                           \
        const uint64_t args[9] = {__VA_ARGS__};                                                    \
        int rc = io->call(io->ctx, fn, args);                                                      \
        if (rc) {                                                                                  \
            res->helper = fn;                                                                      \
            return res->error = rc;                                                                \
        }                                                                                          \
    } while (0)
int main_second_lp4(const main_second_io *io, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                    main_second_result *res) {
    if (!res)
        return -1;
    *res = (main_second_result){0, 15, 0, 0, 0};
    if (!io || !io->mem || !io->call || !io->header || !h || !r || !p || !t)
        return res->error = -1;
    const dfs_prepare_io *m = io->mem;
    if (!m->read || !m->write || !m->read64 || RD(h + 0x100) != 0)
        return res->error = -1;
    uint32_t type = RD(r + 0x1b4);
    if (type != 7 && type != 8)
        return res->error = -1;
    uint64_t ix = io->header + (type == 7 ? 0x18 : 0x20);
    unsigned idx = (RD(ix & ~3ull) >> ((ix & 3u) * 8)) & 255u;
    unsigned freq = RD(io->header + 4 * idx) & 0xfffu;
    res->freq = freq;
    if (freq != 1848)
        return res->error = -1;
    uint32_t active[4];
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = active[i] = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch >= 4 || (used & (1u << ch)) || !QD(h + 32 * ch) || !QD(h + 32 * ch + 8) ||
            RD(r + 108 * ch) < 1 || RD(r + 108 * ch) > 2)
            return res->error = -1;
        used |= 1u << ch;
    }
    if (!(used & 1))
        return res->error = -1;
    res->stage = 1;
    DO(0x6dc4, r, p, t, freq, type, 1);
    if (RD(r + 0x1b0) != freq || RD(r + 0x1b4) != type) {
        res->helper = 0x6dc4;
        return res->error = -2;
    }
    res->stage = 2;
    DO(0x89dc, h, r, 1);
    if (RD(h + 0x100) != 0 || RD(r + 0x1b0) != freq || RD(r + 0x1b4) != type) {
        res->helper = 0x89dc;
        return res->error = -2;
    }
    for (unsigned i = 0; i < 4; i++)
        if (RD(h + 0xd8 + 4 * i) != active[i]) {
            res->helper = 0x89dc;
            return res->error = -2;
        }
    /* H+100 optional branch excluded; original skips a8d0..a988 for zero. */
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = active[i];
        if (ch == 15)
            continue;
        res->ch = ch;
        unsigned ranks = RD(r + 108 * ch);
        uint64_t phy = QD(h + 32 * ch + 8);
        if (ranks < 1 || ranks > 2 || !phy || !QD(h + 32 * ch)) {
            res->helper = 0x89dc;
            return res->error = -2;
        }
        res->stage = 3;
        DO(0x41b8, h, ch, ranks == 2 ? 3 : 0, r, 0, 0, 0x18, 1, 0xff);
        /* 533..1065 MHz PHY pulse path excluded by frequency check. */
        res->stage = 4;
        DO(0x3af4, r, h, ch, ranks, 0, 0);
        res->stage = 5;
        uint32_t v = RD(phy + 0xb4) >> 21;
        WR(r + 0x2b8 + 4 * ch, v);
        WR(phy + 0xafc, (RD(phy + 0xafc) & 0xfffff800u) | v);
        WR(phy + 0xb4, RD(phy + 0xb4) | 0x20000u);
        WR(phy + 0xb4, RD(phy + 0xb4) & ~0x20000u);
        DO(0x6da4, h, ch, r);
    }
    res->stage = 6;
    res->ch = 15;
    return 0;
}
#undef RD
#undef QD
#undef WR
#undef DO

/* main_handoff */
#define RD(a) s->base->read(s->base->ctx, (a))
#define QD(a) s->base->read64(s->base->ctx, (a))
#define WR(a, v) s->base->write(s->base->ctx, (a), (v))
int main_final_registers(dfs_native *s, uint64_t h) {
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !h)
        return -1;
    uint64_t cru = QD(h + 0x88);
    if (cru != 0xfd7c0000ull)
        return -1;
    if (QD(h + 0xc8) != 0xfd59c000ull || QD(h + 0xd0) != 0xfd59d000ull)
        return -1;
    unsigned used = 0;
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        if (ch > 3 || (used & (1u << ch)) || QD(h + 32 * ch + 8) != 0xfe0c0000ull + ch * 0x10000ull)
            return -1;
        used |= 1u << ch;
    }
    if (!used)
        return -1;
    WR(cru + 0x850, 0x22012201);
    WR(cru + 0x854, 0x00200020);
    WR(cru + 0x85c, 0x22012201);
    WR(cru + 0x860, 0x00200020);
    WR(cru + 0x850, 0x88048804);
    WR(cru + 0x854, 0x00800080);
    WR(cru + 0x85c, 0x88048804);
    WR(cru + 0x860, 0x00800080);
    WR(cru + 0x858, 0x00630063);
    WR(cru + 0x864, 0x00630063);
    for (unsigned i = 0; i < 4; i++) {
        unsigned ch = RD(h + 0xd8 + 4 * i);
        if (ch == 15)
            continue;
        uint64_t phy = QD(h + 32 * ch + 8);
        WR(phy + 0x18, RD(phy + 0x18) | 0x1000u);
        WR(QD(h + (ch > 1 ? 0xd0 : 0xc8)) + 0x1c + 0x30 * (ch & 1u), 0x000f000f);
    }
    return 0;
}
int main_handoff_record(const uint8_t *header, unsigned len, unsigned type, uint64_t reserved,
                        uint8_t *out, unsigned outlen) {
    if (!header || !out || len != 0x130 || outlen < 0x140 || (type != 7 && type != 8))
        return -1;
    if (header[0] != 0x78 || header[1] != 0x56 || header[2] != 0x34 || header[3] != 0x12)
        return -1;
    /* Non-overlapping caller buffers required. Explicit little endian. */
    for (unsigned i = 0; i < 4; i++) {
        out[i] = (uint8_t)(len >> (8 * i));
        out[4 + i] = (uint8_t)(type >> (8 * i));
    }
    for (unsigned i = 0; i < 8; i++)
        out[8 + i] = (uint8_t)(reserved >> (8 * i));
    for (unsigned i = 0; i < len; i++)
        out[16 + i] = header[i];
    return 0;
}
static void put_le(uint8_t *out, uint64_t v, unsigned n) {
    for (unsigned i = 0; i < n; i++)
        out[i] = (uint8_t)(v >> (8 * i));
}
int main_uart_record(uint32_t config, uint8_t *out, unsigned outlen) {
    if (!out || outlen < 40)
        return -1;
    for (unsigned i = 0; i < 40; i++)
        out[i] = 0;
    unsigned port = config >> 28;
    if (port > 9)
        return 0;
    put_le(out + 4, 1, 4);
    put_le(out + 8, port ? 0xfeb40000ull + (port - 1) * 0x10000ull : 0xfd890000ull, 8);
    put_le(out + 16, config & 0xffffffu, 4);
    put_le(out + 20, (config >> 24) & 15u, 4);
    put_le(out + 24, port, 4);
    return 0;
}
static void wr64(dfs_native *s, uint64_t a, uint64_t v) {
    WR(a, (uint32_t)v);
    WR(a + 4, (uint32_t)(v >> 32));
}
int main_platform_descriptor(dfs_native *s, uint64_t h) {
    if (!s || !s->base || !s->base->write || !h || (h & 7))
        return -1;
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i, 0xf7000000ull + 0x1000000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 8, 0xfe0c0000ull + 0x10000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 16, 0xfd800000ull + 0x4000ull * i);
    for (unsigned i = 0; i < 4; i++)
        wr64(s, h + 32 * i + 24, 0xfe000000ull + 0x2000ull * i);
    wr64(s, h + 0xc8, 0xfd59c000);
    wr64(s, h + 0xd0, 0xfd59d000);
    wr64(s, h + 0x98, 0xfd586000);
    wr64(s, h + 0xa0, 0xfd587000);
    wr64(s, h + 0x88, 0xfd7c0000);
    wr64(s, h + 0xb8, 0xfd8d0000);
    wr64(s, h + 0xc0, 0xfd588000);
    wr64(s, h + 0x80, 0xfd58a000);
    wr64(s, h + 0x90, 0xfd59e000);
    return 0;
}
static int poll_any(dfs_native *s, uint64_t a, uint32_t mask, int nonzero) {
    for (unsigned i = 0; i < s->polls; i++)
        if (!!(RD(a) & mask) == nonzero)
            return 0;
    return -2;
}
int main_platform_handshake(dfs_native *s, uint64_t h) {
    if (!s || !s->base || !s->base->read || !s->base->read64 || !s->base->write || !s->polls || !h)
        return -1;
    if (QD(h + 0xb8) != 0xfd8d0000ull)
        return -1;
    uint64_t b = 0xfd8d8000ull;
    WR(b + 0x110, 0xf000f000);
    if (poll_any(s, b + 0x118, 0xf0000000, 1) || poll_any(s, b + 0x120, 0xf0000000, 1))
        return -2;
    WR(b + 0x160, 0x30003);
    WR(b + 0x154, 0x30003);
    if (poll_any(s, b + 0x184, 3, 1))
        return -2;
    WR(b + 0x154, 0x30000);
    if (poll_any(s, b + 0x184, 3, 0))
        return -2;
    WR(b + 0x160, 0x30000);
    WR(b + 0x110, 0xf0000000);
    return 0;
}
#undef RD
#undef QD
#undef WR

/* main_map */
#define RD(a) s->base->read(s->base->ctx, (a))
#define QD(a) s->base->read64(s->base->ctx, (a))
#define WR(a, v) s->base->write(s->base->ctx, (a), (v))
static uint32_t rdbyte(dfs_native *s, uint64_t a) {
    return (RD(a & ~3ull) >> ((a & 3u) * 8)) & 255u;
}
/* b4e0..b520, b6f8..b6fc: select table and selector using header fields.
 * Only accept the observed v1.18 LP4/4X layout and known GRF bases. */
static int setup(dfs_native *s, uint64_t h, map_input *m) {
    if (!s || !s->base || !s->base->read || !s->base->write || !s->base->read64 || !s->header || !h)
        return -1;
    if (RD(s->header) != 0x12345678u || rdbyte(s, s->header + 0xa) != 13 ||
        rdbyte(s, s->header + 0x22) != 60)
        return -1;
    uint64_t sub = s->header + 4 * rdbyte(s, s->header + 0xa),
             table = s->header + 4 * rdbyte(s, s->header + 0x22);
    m->selector = rdbyte(s, sub + 0xa);
    if (m->selector != 2)
        return -1;
    static const uint32_t expected[7] = {0, 0, 0x800, 0x1000, 0x2000, 0, 0x400000};
    for (unsigned i = 0; i < 7; i++) {
        m->table[i] = RD(table + 4 * i);
        if (m->table[i] != expected[i])
            return -1;
    }
    m->grf0 = QD(h + 0x98);
    m->grf1 = QD(h + 0xa0);
    m->grf2 = QD(h + 0x90);
    if (m->grf0 != 0xfd586000ull || m->grf1 != 0xfd587000ull || m->grf2 != 0xfd59e000ull)
        return -1;
    for (unsigned i = 0; i < 4; i++) {
        m->active[i] = RD(h + 0xd8 + 4 * i);
        if (m->active[i] != i)
            return -1;
    }
    return 0;
}
int main_map_lp4_native(dfs_native *s, uint64_t h, uint64_t r, main_map_result *res) {
    if (!res)
        return -1;
    *res = (main_map_result){0, 0, 0, 0};
    map_input m = {0};
    if (!r || setup(s, h, &m))
        return res->error = -1;
    m.type = RD(r + 0x1b4);
    if ((m.type != 7 && m.type != 8) || RD(r + 0x1b0) != 1848 || RD(h + 0x100))
        return res->error = -1;
    res->selector = m.selector;
    res->stage = 1;
    uint64_t cap = 0;
    for (unsigned i = 0; i < 4; i++) {
        uint32_t *g = m.g[i];
        for (unsigned j = 0; j < 27; j++)
            g[j] = RD(r + 108 * i + 4 * j);
        /* Explicitly reject asymmetric, three-quarter, narrow-die and other
   * geometries outside this tested 4 GiB target. */
        if (g[0] < 1 || g[0] > 2 || g[1] != 10 || g[2] != 3 || g[3] != 1 || g[4] != 1 ||
            g[5] != 0 || g[6] < 14 || g[6] > 18 || g[7] != (g[0] == 2 ? g[6] : 0) ||
            g[14] != (g[0] == 2 ? 4u : 0u))
            return res->error = -2;
        if (i)
            for (unsigned j = 0; j < 15; j++)
                if (g[j] != m.g[0][j])
                    return res->error = -2;
        cap += rank_capacity(g, 15, m.type);
    }
    res->capacity = cap;
    if (cap != 0x100000000ull)
        return res->error = -2;
    res->stage = 2;
    map_io io = {s->base->read, s->base->write, s->base->ctx};
    int rc = channel_map(&io, &m);
    if (rc)
        return res->error = rc;
    /* Original b520 stores the return from bb34. */
    WR(r + 0x1bc, (uint32_t)rc);
    res->stage = 3;
    return 0;
}
int main_cold_mapped_native(dfs_native *s, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            unsigned type, main_mapped_result *res) {
    if (!res)
        return -1;
    *res = (main_mapped_result){0};
    map_input m = {0};
    if (setup(s, h, &m))
        return res->map.error = -1;
    int rc = main_cold_lp4_native(s, h, r, p, t, type, &res->cold);
    if (rc)
        return rc;
    return main_map_lp4_native(s, h, r, &res->map);
}
#undef RD
#undef QD
#undef WR
