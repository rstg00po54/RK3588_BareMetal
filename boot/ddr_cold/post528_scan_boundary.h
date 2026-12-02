#ifndef DDR_POST528_SCAN_BOUNDARY_H
#define DDR_POST528_SCAN_BOUNDARY_H
#include "cold_steps.h"
/* Fixed type8 / 528 MHz / FSP0 offline reference, not a live driver.
 * State must be retained across the same channel's scan. */
struct post528_scan_saved
{
    uint32_t c180, g4, g18, g24, g130;
    unsigned active, ch;
};
int post528_scan_pause(const struct cold_io *, unsigned ch, unsigned polls,
                       struct post528_scan_saved *);
int post528_scan_resume(const struct cold_io *, unsigned ch, struct post528_scan_saved *);
int post528_scan_shell(const struct cold_io *, unsigned ch);
#endif
