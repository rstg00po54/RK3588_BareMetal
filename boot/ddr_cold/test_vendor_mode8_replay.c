#include "train528_mode8.h"
#include <assert.h>
#include <stdio.h>
#include <inttypes.h>
/* CH0 vendor interpreter read stream, 528 MHz, recorded third MODE8 RAW.
 * Other reads are synthetic. This tests instruction translation, not PHY. */
static const char fixture[] =
    "f7010280:20000000 f7010280:20000000 f7010208:0 f7010208:1 fe0c0004:20 fe0c0050:0 "
    "fe0c00b0:2ef61 fe0c0008:800000 fe0c00b8:210 fe0c0004:20 fe0c0004:20 fe0c0014:2f fe0c0160:0 "
    "fe0c0a24:2 fe0c0a24:42 fe0c0a24:4042 fe0c0a24:4043 fe0c0a24:4043 fe0c0a24:4042 fe0c0a24:42 "
    "fe0c00b8:210 fe0c00b0:82ef61 fe0c00b4:5dfc0202 fe0c01f0:1df01d7 fe0c01fc:1df01cf "
    "fe0c0208:1cf01cf fe0c0214:1cf01d7 fe0c0220:1d701d7 fe0c022c:1df01d7 fe0c0238:1df01d7 "
    "fe0c0244:1df01df fe0c0250:1d701d7 fe0c0254:ff00ff fe0c0004:4000020 fe0c0010:0 fe0c0dd0:0 "
    "fe0c0dd8:0 fe0c0dd4:0 fe0c0ddc:0 fe0c0dd0:1 fe0c0dd8:1 fe0c0dd4:1 fe0c0ddc:1 fe0c0dd0:9 "
    "fe0c0dd8:9 fe0c0dd4:9 fe0c0ddc:9 fe0c0dd0:49 fe0c0dd8:49 fe0c0dd4:49 fe0c0ddc:49 fe0c0dd0:249 "
    "fe0c0dd8:249 fe0c0dd4:249 fe0c0ddc:249 fe0c0dd0:1249 fe0c0dd8:1249 fe0c0dd4:1249 "
    "fe0c0ddc:1249 fe0c0dd0:9249 fe0c0dd8:9249 fe0c0dd4:9249 fe0c0ddc:9249 fe0c0dd0:49249 "
    "fe0c0dd8:49249 fe0c0dd4:49249 fe0c0ddc:49249 fe0c0dd0:249249 fe0c0dd8:249249 fe0c0dd4:249249 "
    "fe0c0ddc:249249 fe0c0dd0:1249249 fe0c0dd8:1249249 fe0c0dd4:1249249 fe0c0ddc:1249249 "
    "fe0c0050:0 fe0c0050:1000000 fe0c0010:200 fe0c0014:0 fe0c0004:4000020 fe0c0050:0 "
    "fe0c0050:1000000 fe0c00e8:0 fe0c00ec:0 fe0c00b0:82ef61 fe0c0160:0 fe0c0050:0 fe0c0050:1000000 "
    "f7010280:a0000000 f7010208:11 f7010208:10";
struct replay {
    const char *p;
    unsigned reads, writes, delays;
    uint32_t hash;
};
static uint32_t rd(void *ctx, uintptr_t a) {
    struct replay *r = ctx;
    uint32_t want, v;
    int n = 0;
    assert(sscanf(r->p, " %" SCNx32 ":%" SCNx32 "%n", &want, &v, &n) == 2 && n);
    if (a != want)
        fprintf(stderr, "read %u: expected %08" PRIx32 " got %08" PRIxPTR "\n", r->reads, want, a);
    assert(a == want);
    r->p += n;
    r->reads++;
    return v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v) {
    struct replay *r = ctx;
    r->hash = (r->hash ^ (uint32_t)a) * 0x01000193U;
    r->hash = (r->hash ^ v) * 0x01000193U;
    r->writes++;
}
static void delay(void *ctx, unsigned us) {
    struct replay *r = ctx;
    assert(us == 1);
    r->delays++;
}
int main(void) {
    struct replay r = {.p = fixture, .hash = 0x811c9dc5};
    struct cold_io i = {&r, rd, wr, delay};
    struct cold_mode8_result v;
    assert(!cold_train528_mode8(&i, 0, 1000, &v));
    printf("reads=%u writes=%u delays=%u hash=%08" PRIx32 "\n", r.reads, r.writes, r.delays,
           r.hash);
    assert(!*r.p && r.reads == 91 && r.writes == 161 && r.delays == 3 && r.hash == 0x3e4ada04);
    puts("vendor read sequence and write digest PASS");
}
