#ifndef DDR_POST528_RECOVERED_H
#define DDR_POST528_RECOVERED_H
#include "cold_steps.h"
/* Offline reference for single-rank type8, fixed bank0, col10, bank3,
 * geometry words 3 and 4 = 1. No live driver integration. */
int post528_refresh_reference(const struct cold_io *, unsigned ch, unsigned row, unsigned freq,
                              unsigned polls);
int post528_cb78_reference(const struct cold_io *, unsigned ch, uint32_t e8, uint32_t ec);
#endif
