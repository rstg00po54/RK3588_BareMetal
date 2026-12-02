#ifndef VENDOR1848_CB78_H
#define VENDOR1848_CB78_H
#if __has_include("internal.h")
#include "internal.h"
#else
#include "dfs_prepare.h"
#endif
/* Original CB78..CCB4, including native V36 B98C timing calculation.
 * Callback-only LP4/4X, caller owns descriptor and hardware state validation.
 * No mapping publication, polling, or physical backend. */
int vendor1848_cb78(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r);
#endif
