#ifndef RK3588_PWM_BACKLIGHT_H
#define RK3588_PWM_BACKLIGHT_H
/* LubanCat-4IO PWM0 M2, GPIO1_A2, 24MHz nominal, 40kHz.
 * Exclusive cold-board ownership required. 0..100 is duty percent.
 * Return 0 on register readback success, not optical verification. */
int pwm_backlight_start(unsigned percent);
int pwm_backlight_set(unsigned percent);
int pwm_backlight_stop(void);
#endif
