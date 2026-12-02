/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef DISPLAY_PLL_GRF_H
#define DISPLAY_PLL_GRF_H
#include <stdint.h>
#include "display_cru.h"
/* Read only; unavailable or non-integral PLL rates are returned as zero.
 * Stable clock ownership and accessible CRU mapping are required. */
int display_pll_read(const struct display_cru_io *, struct display_pll_rates *);
/* Requires powered GRF APB and exclusive ownership. No shared clock writes. */
int display_grf_dphy(const struct display_cru_io *, unsigned port);
int display_grf_rgb888(const struct display_cru_io *, unsigned port);
#endif
