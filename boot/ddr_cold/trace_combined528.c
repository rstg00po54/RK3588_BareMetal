/* Offline write-trace harness for the 528 MHz combined training path.
 * Reads a synthetic register seed from stdin. Never accesses physical MMIO. */
#include "train528.h"
#include "train528_mode8.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#define CTL 0xf7000000UL
#define PHY 0xfe0c0000UL
struct reg
{
    uintptr_t a;
    uint32_t v;
};
static struct reg reg[512];
static unsigned n;
static uint32_t get(uintptr_t a)
{
    for (unsigned j = 0; j < n; j++)
        if (reg[j].a == a)
            return reg[j].v;
    return 0;
}
static void set(uintptr_t a, uint32_t v)
{
    unsigned j = 0;
    while (j < n && reg[j].a != a)
        j++;
    if (j == n)
    {
        if (n == 512)
            exit(2);
        n++;
    }
    reg[j] = (struct reg){a, v};
}
static uint32_t rd(void *ctx, uintptr_t a)
{
    (void)ctx;
    uint32_t v = get(a);
    if (a == CTL + 0x10c84)
        return 1;
    if (a == CTL + 0x10080)
        return v & 0x7fffffffU;
    if (a == CTL + 0x10090)
        return 0x10000;
    if (a == CTL + 0x10094)
    {
        unsigned d = (get(PHY + 0xa2c) >> 6) & 31;
        return (0x55500U & (1U << d)) ? 0x5c : 0;
    }
    if (a == PHY + 0xa24 && (v & 1))
        return v | 2;
    return v;
}
static void wr(void *ctx, uintptr_t a, uint32_t v)
{
    (void)ctx;
    set(a, v);
    printf("W %08" PRIxPTR " %08" PRIx32 "\n", a, v);
}
static void delay(void *ctx, unsigned us)
{
    (void)ctx;
    (void)us;
}
int main(void)
{
    uintptr_t a;
    uint32_t v;
    while (scanf("%" SCNxPTR " %" SCNx32, &a, &v) == 2)
        set(a, v);
    struct cold_io io = {0, rd, wr, delay};
    struct cold_ca_result ca;
    struct cold_mode8_result m;
    int rc = cold_train528_ca_hold(&io, 0, 1000, &ca);
    if (!rc)
        rc = cold_train528_mode8_held(&io, 0, 1000, &m);
    printf("RC %d\n", rc);
    return rc ? 1 : 0;
}
