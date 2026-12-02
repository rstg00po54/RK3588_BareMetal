/* SPDX-License-Identifier: GPL-2.0-only */
#include "pwm_backlight.h"
#include <stdint.h>
#define GATE 0xfd7f0804u
#define RESET 0xfd7f0a04u
#define SELECT 0xfd7f0308u
#define PWM 0xfd8b0000u
#define MUX 0xfd5f8020u
#define GPIO_DR 0xfec20000u
#define GPIO_DDR 0xfec20008u
#define GPIO_EXT 0xfec20070u
static inline uint32_t rd(uintptr_t a)
{
    __asm__ volatile("dsb sy" ::: "memory");
    uint32_t v = *(volatile uint32_t *)a;
    __asm__ volatile("dsb sy" ::: "memory");
    return v;
}
static inline void wr(uintptr_t a, uint32_t v)
{
    *(volatile uint32_t *)a = v;
    __asm__ volatile("dsb sy" ::: "memory");
}
static int wait_1ms(void)
{
    uint64_t hz, start, now;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(hz));
    if (hz < 1000u)
        return -1;
    __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(start));
    for (unsigned i = 0; i < 1000000u; ++i)
    {
        __asm__ volatile("isb; mrs %0, cntpct_el0" : "=r"(now));
        if (now - start >= (hz + 999u) / 1000u)
            return 0;
    }
    return -1;
}
static int disconnect(void)
{
    wr(GPIO_DR, 0x40000u);
    wr(MUX, 0x0f000000u);
    wr(PWM + 12u, 8u);
    return ((rd(MUX) & 0xf00u) || (rd(PWM + 12u) & 1u) || (rd(GPIO_EXT) & 4u)) ? -1 : 0;
}
int pwm_backlight_start(unsigned percent)
{
    if (percent > 100u || (rd(MUX) & 0xf00u) || !(rd(GPIO_DDR) & 4u) || !(rd(GPIO_EXT) & 0x10000u))
        return -1;
    wr(GPIO_DR, 0x40000u);
    wr(GATE, 0x30000000u);
    if ((rd(GATE) | rd(RESET)) & 0x3000u)
        return -1;
    for (unsigned i = 0; i < 4u; ++i)
        if (rd(PWM + 12u + 16u * i) & 1u)
            return -1;
    wr(SELECT, 0x06000400u);
    if ((rd(SELECT) & 0x600u) != 0x400u)
        return -1;
    wr(PWM + 12u, 0x48u);
    wr(PWM + 4u, 600u);
    wr(PWM + 8u, 6u * percent);
    wr(PWM + 12u, 8u);
    if (wait_1ms())
        goto fail;
    wr(PWM + 12u, 0xbu);
    if (rd(PWM + 12u) != 0xbu || rd(PWM + 4u) != 600u || rd(PWM + 8u) != 6u * percent)
        goto fail;
    wr(MUX, 0x0f000b00u);
    if ((rd(MUX) & 0xf00u) != 0xb00u)
        goto fail;
    return 0;
fail:
    return disconnect() ? -2 : -1;
}
int pwm_backlight_set(unsigned percent)
{
    if (percent > 100u || (rd(MUX) & 0xf00u) != 0xb00u || ((rd(GATE) | rd(RESET)) & 0x3000u) ||
        rd(PWM + 12u) != 0xbu || rd(PWM + 4u) != 600u)
        return -1;
    wr(PWM + 12u, 0x4bu);
    wr(PWM + 8u, 6u * percent);
    wr(PWM + 12u, 0xbu);
    return rd(PWM + 8u) == 6u * percent && rd(PWM + 12u) == 0xbu ? 0 : -1;
}
int pwm_backlight_stop(void)
{
    uint32_t mux = rd(MUX) & 0xf00u;
    if (!mux)
    {
        wr(GPIO_DR, 0x40000u);
        return (rd(GPIO_EXT) & 4u) ? -1 : 0;
    }
    if (mux != 0xb00u)
        return -1;
    if ((rd(GATE) | rd(RESET)) & 0x3000u)
    {
        wr(GPIO_DR, 0x40000u);
        wr(MUX, 0x0f000000u);
        return -1;
    }
    return disconnect();
}
