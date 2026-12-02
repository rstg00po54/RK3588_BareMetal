/* Offline native comparison of fixed 528 MHz controller and PHY subroutines. */
#include "cold_steps.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
int cold_ctl528_profile(const struct cold_io *, unsigned, unsigned);
int cold_phy528_electrical(const struct cold_io *, unsigned, unsigned);
int cold_phy528_timing(const struct cold_io *, unsigned);
int cold_phy528_timing_second(const struct cold_io *, unsigned);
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
    if (a == CTL + 0x10c84)
        return 1;
    return get(a);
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
    struct cold_io io = {0, rd, wr, delay};
    for (unsigned mode = 0; mode < 2; mode++)
    {
        n = 0;
        printf("STAGE %u\n", 3 * mode);
        if (cold_ctl528_profile(&io, 0, mode))
            return 1;
        set(PHY, 0x44005011);
        set(PHY + 0xa1c, 0x20820);
        set(PHY + 0xb0, 0x2000017e);
        set(PHY + 0xb4, 0x00200100);
        set(PHY + 0xb8, 0x2640);
        set(PHY + 0xbf4, 9);
        printf("STAGE %u\n", 3 * mode + 1);
        if (cold_phy528_electrical(&io, 0, 1000))
            return 1;
        printf("STAGE %u\n", 3 * mode + 2);
        if (mode ? cold_phy528_timing_second(&io, 0) : cold_phy528_timing(&io, 0))
            return 1;
    }
    return 0;
}
