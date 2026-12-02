#include "main528_flow.h"
#include "post528_50bc.h"
#include <assert.h>
#include <stdio.h>
struct mock {
    unsigned gates, fail, late, retain, final, writes;
};
static int gate(void *c, const struct main528_result *r) {
    struct mock *m = c;
    assert(r->stage != MAIN528_DONE);
    return ++m->gates == m->fail ? -92 : 0;
}
static uint32_t rd(void *c, uintptr_t a) {
    (void)c;
    (void)a;
    return 0;
}
static void wr(void *c, uintptr_t a, uint32_t v) {
    (void)a;
    (void)v;
    ((struct mock *)c)->writes++;
}
static void delay(void *c, unsigned u) {
    (void)c;
    (void)u;
}
static int mr(void *c, uint64_t a, uint32_t *v) {
    (void)c;
    (void)a;
    *v = 0;
    return 0;
}
static int mw(void *c, uint64_t a, uint32_t v) {
    (void)c;
    (void)a;
    (void)v;
    return 0;
}
static int pub(void *c, uintptr_t a, const uint8_t *p, size_t n) {
    (void)c;
    (void)a;
    (void)p;
    (void)n;
    return 0;
}
#define IGN(x) (void)(x)
int cold_probe528(const struct cold_io *i, unsigned p, struct probe528_result *r) {
    IGN(i);
    IGN(p);
    IGN(r);
    return 0;
}
int cold_second528(const struct cold_io *i, unsigned p, const struct probe528_result *r,
                   struct first528_result *s) {
    IGN(i);
    IGN(p);
    IGN(r);
    IGN(s);
    return 0;
}
int cold_train528_ca_hold(const struct cold_io *i, unsigned c, unsigned p,
                          struct cold_ca_result *r) {
    IGN(i);
    IGN(c);
    IGN(p);
    IGN(r);
    return 0;
}
int cold_train528_mode8_held(const struct cold_io *i, unsigned c, unsigned p,
                             struct cold_mode8_result *r) {
    IGN(i);
    IGN(c);
    IGN(p);
    IGN(r);
    return 0;
}
int cold_mrr_fragment(const struct cold_io *i, unsigned c, unsigned rank, unsigned mrn, unsigned p,
                      uint8_t *v) {
    IGN(i);
    IGN(c);
    IGN(rank);
    IGN(mrn);
    IGN(p);
    *v = 1;
    return 0;
}
int post528_50bc_reference(const struct cold_io *i, const struct lp4x_geo g[4], unsigned p) {
    IGN(i);
    IGN(g);
    IGN(p);
    return 0;
}
int post528_walk_reference(const struct post528_walk_io *i, struct post528_walk_result *r) {
    IGN(i);
    IGN(r);
    return 0;
}
int post528_late_channel(const struct cold_io *i, unsigned c, unsigned p,
                         struct post528_late_result *r) {
    IGN(c);
    IGN(p);
    IGN(r);
    ((struct mock *)i->ctx)->late++;
    return 0;
}
int post528_late_channel_retain(const struct cold_io *i, unsigned c, unsigned p,
                                struct post528_late_result *r) {
    IGN(c);
    IGN(p);
    IGN(r);
    ((struct mock *)i->ctx)->retain++;
    return 0;
}
int post528_finalize_reference(const struct cold_io *i, const struct probe528_result *p,
                               const struct first528_result *s, unsigned mask,
                               post528_publish_bytes f, void *c, const uint8_t t[780],
                               const uint8_t u[320], struct post528_finalize_result *r) {
    IGN(p);
    IGN(s);
    IGN(f);
    IGN(c);
    IGN(t);
    IGN(u);
    IGN(r);
    assert(mask == 15);
    ((struct mock *)i->ctx)->final++;
    return 0;
}
int main(void) {
    struct mock m;
    struct main528_result r;
    uint8_t tags[780] = {0}, param[320] = {0};
    struct main528_platform p = {.mmio = {&m, rd, wr, delay},
                                 .memory = {&m, mw, mr},
                                 .gate = gate,
                                 .publish = pub,
                                 .ctx = &m,
                                 .tags = tags,
                                 .param = param};
    for (unsigned k = 0; k < 3; k++) {
        m = (struct mock){0};
        p.skip_late_training = k == 2;
        p.retain_zero_scores = k == 1;
        assert(!main528_flow(&p, 4, &r));
        assert(m.gates == 14 && m.final == 1 && r.stage == MAIN528_DONE && m.writes == 14 &&
               r.trained_mask == 15);
        assert(m.late == (k == 0 ? 4 : 0) && m.retain == (k == 1 ? 4 : 0) &&
               r.late_mask == (k == 2 ? 0 : 15) && r.bypassed_mask == (k == 2 ? 15 : 0));
    }
    for (unsigned j = 1; j <= 14; j++) {
        m = (struct mock){.fail = j};
        assert(main528_flow(&p, 4, &r) == -92 && m.gates == j && !m.late && !m.retain && !m.final);
    }
    m = (struct mock){0};
    p.retain_zero_scores = 1;
    assert(main528_flow(&p, 4, &r) == -1 && !m.gates && !m.writes);
    puts("3 modes + 14 gate refusals + conflicting options PASS (stubbed orchestration)");
}
