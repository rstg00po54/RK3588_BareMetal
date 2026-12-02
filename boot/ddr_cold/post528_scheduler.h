#ifndef DDR_POST528_SCHEDULER_H
#define DDR_POST528_SCHEDULER_H
#include "cold_steps.h"
/* type8 only; timing fields follow original T offsets, seed is R[ch]+3c..53.
 * Output updates the descriptor bytes as well as six ordered MMIO words.
 * No live integration; caller must establish true original parameter provenance. */
struct post528_sch_input {
    uint32_t t24, t28, t30, t38, t40, t44, t48, t4c, t5c, t6c, ta8, tc8, t1e8, t1ec, t1f0;
    unsigned param40, table13;
};
int post528_sch_calculate(const struct post528_sch_input *, uint8_t record[24]);
int post528_sch_reference(const struct cold_io *, unsigned ch, const struct post528_sch_input *,
                          uint8_t record[24]);
#endif
