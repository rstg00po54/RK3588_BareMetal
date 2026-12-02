#ifndef DDR_POST528_50BC_H
#define DDR_POST528_50BC_H
#include "cold_steps.h"
#include "lp4x_geometry.h"
/* Fixed-board offline reference: all four channels, one rank each,
 * type8, 528 MHz, exact geometry, H flags [0,13,1,1,0,0,0].
 * No live firmware integration. Caller must establish original pre-state. */
int post528_50bc_reference(const struct cold_io *, const struct lp4x_geo geo[4], unsigned polls);
#endif
