#include "post528_late.h"
#include "post528_scan_boundary.h"
#include "post528_scan_sweep.h"
/* Original ccb4 -> first sweep -> acdc -> second sweep -> b6d8
 * -> cd78. At fixed 528, mask18/w7=0 skips CA, enters MODE8,
 * and b154/3af4 returns without MMIO. Not a live driver. */
int post528_late_channel(const struct cold_io *i,unsigned ch,unsigned polls,struct post528_late_result *r){
    if(!i||!i->read||!i->write||!i->delay_us||ch>=4||!polls||!r)return COLD_BAD_ARG;
    struct post528_scan_saved s={0};int rc;
    r->stage=1;rc=post528_scan_pause(i,ch,polls,&s);if(rc)return rc;
    r->stage=2;rc=post528_scan_sweep_first(i,ch,r->groups);if(rc)return rc;
    r->stage=3;rc=post528_scan_shell(i,ch);if(rc)return rc;
    r->stage=4;rc=post528_scan_sweep_second(i,ch,r->lanes);if(rc)return rc;
    r->stage=5;rc=cold_train528_mode8(i,ch,polls,&r->mode8);if(rc)return rc;
    r->stage=6;rc=post528_scan_resume(i,ch,&s);if(rc)return rc;
    r->stage=7;return COLD_OK;
}
