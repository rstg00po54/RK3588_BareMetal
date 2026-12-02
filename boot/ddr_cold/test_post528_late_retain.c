#include "post528_late.h"
#include "post528_scan_boundary.h"
#include "post528_scan_sweep.h"
#include <assert.h>
#include <stdio.h>
struct mock
{
    uint32_t taps[20], before[20], pulse;
    unsigned ch, model, broken, writes, delays, mode8, resume, pause, first, second, shell;
};
static uint32_t mask(unsigned j)
{
    return j < 18 ? 0x0003ba00U : 0xffffba00U;
}
static unsigned off(struct mock *m, uintptr_t a)
{
    return (unsigned)(a - (0xfe0c0000UL + m->ch * 0x10000UL));
}
static uint32_t rd(void *v, uintptr_t a)
{
    struct mock *m = v;
    unsigned o = off(m, a);
    if (o == 0x50)
        return m->pulse;
    assert(o >= 0xb00 && o <= 0xb4c && !(o & 3));
    return m->taps[(o - 0xb00) / 4];
}
static void wr(void *v, uintptr_t a, uint32_t x)
{
    struct mock *m = v;
    unsigned o = off(m, a);
    m->writes++;
    if (o == 0x50)
    {
        m->pulse = x;
        return;
    }
    assert(o >= 0xb00 && o <= 0xb4c && !(o & 3));
    unsigned j = (o - 0xb00) / 4;
    if (!(m->broken && j == 0))
        m->taps[j] = x;
}
static void delay(void *v, unsigned us)
{
    struct mock *m = v;
    assert(us == 1);
    m->delays++;
}
int post528_scan_pause(const struct cold_io *i, unsigned c, unsigned p,
                       struct post528_scan_saved *s)
{
    ((struct mock *)i->ctx)->pause++;
    (void)p;
    s->ch = c;
    s->active = 2;
    return 0;
}
int post528_scan_resume(const struct cold_io *i, unsigned c, struct post528_scan_saved *s)
{
    struct mock *m = i->ctx;
    assert(c == s->ch && s->active == 2);
    m->resume++;
    return 0;
}
int post528_scan_shell(const struct cold_io *i, unsigned c)
{
    ((struct mock *)i->ctx)->shell++;
    (void)c;
    return 0;
}
int post528_scan_sweep_first(const struct cold_io *i, unsigned c, uint32_t r[2])
{
    struct mock *m = i->ctx;
    assert(c == m->ch);
    m->first++;
    for (unsigned j = 0; j < 20; j++)
        m->taps[j] = 0xa5a5a5a5U & ~mask(j);
    for (unsigned j = 0; j < 2; j++)
        r[j] = m->model == 1 ? 0x12340000U : 0;
    return 0;
}
int post528_scan_sweep_second(const struct cold_io *i, unsigned c, uint32_t r[16])
{
    struct mock *m = i->ctx;
    assert(c == m->ch);
    m->second++;
    for (unsigned j = 0; j < 16; j++)
        r[j] = m->model ? 0x12340000U : 0;
    return 0;
}
int cold_train528_mode8(const struct cold_io *i, unsigned c, unsigned p,
                        struct cold_mode8_result *r)
{
    struct mock *m = i->ctx;
    (void)p;
    (void)r;
    assert(c == m->ch);
    m->mode8++;
    return 0;
}
static void seed(struct mock *m, unsigned ch, unsigned model)
{
    *m = (struct mock){.ch = ch, .model = model};
    for (unsigned j = 0; j < 20; j++)
        m->before[j] = m->taps[j] = 0xdeadbeefU ^ (j * 0x101U);
}
int main(void)
{
    struct mock m;
    struct cold_io i = {&m, rd, wr, delay};
    struct post528_late_result r;
    for (unsigned c = 0; c < 4; c++)
    {
        seed(&m, c, 0);
        assert(!post528_late_channel_retain(&i, c, 4, &r) && r.zero_scores == 18 &&
               r.restored_taps == 20 && m.writes == 22 && m.delays == 1 && m.resume == 1 &&
               m.mode8 == 1);
        for (unsigned j = 0; j < 20; j++)
            assert(m.taps[j] == ((0xa5a5a5a5U & ~mask(j)) | (m.before[j] & mask(j))));
        seed(&m, c, 0);
        assert(!post528_late_channel(&i, c, 4, &r) && r.zero_scores == 18 && !r.restored_taps &&
               !m.writes && m.resume == 1);
        seed(&m, c, 1);
        assert(!post528_late_channel_retain(&i, c, 4, &r) && !r.zero_scores && !r.restored_taps &&
               !m.writes && m.resume == 1);
        seed(&m, c, 2);
        assert(post528_late_channel_retain(&i, c, 4, &r) == -11 && r.zero_scores == 2 && !m.mode8 &&
               !m.resume && !m.writes);
        seed(&m, c, 0);
        m.broken = 1;
        assert(post528_late_channel_retain(&i, c, 4, &r) == -10 && !m.mode8 && !m.resume);
    }
    for (unsigned c = 0; c < 4; c++)
    {
        seed(&m, c, 0);
        assert(!post528_late_split(&i, c, 4, &r) && r.stage == 7 && m.pause == 1 && m.resume == 1 &&
               m.first == (c == 1 || c == 2) && m.second == (c == 2) && m.shell == (c == 2) &&
               m.mode8 == (c == 3));
    }
    for (unsigned c = 0; c < 4; c++)
        for (unsigned k = 0; k < 4; k++)
        {
            seed(&m, c, 0);
            assert(!post528_late_subset(&i, c, 4, k, &r) && r.stage == 7 && m.pause == 1 &&
                   m.resume == 1 && m.first == (k == 1 || k == 2) && m.second == (k == 2) &&
                   m.shell == (k == 2) && m.mode8 == (k == 3));
        }
    assert(post528_late_split(&i, 4, 4, &r) == COLD_BAD_ARG);
    assert(post528_late_subset(&i, 0, 4, 4, &r) == COLD_BAD_ARG);
    puts("retain: four channels x five cases; split: four subsets plus 16 channel/subset pairs and "
         "invalid inputs PASS");
    return 0;
}
