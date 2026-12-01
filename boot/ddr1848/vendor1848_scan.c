#include "vendor1848_scan.h"
#include "vendor1848_set.h"
#include "vendor1848_voltage.h"
#include "adjust_full.h"
struct measure_ctx {dfs_native *s;uint64_t ctl,phy;};
static uint32_t rd(struct measure_ctx*c,uint64_t a){return c->s->base->read(c->s->base->ctx,a);}
static void wr(struct measure_ctx*c,uint64_t a,uint32_t v){c->s->base->write(c->s->base->ctx,a,v);}
static uint32_t pr(void*x,uint32_t o){struct measure_ctx*c=x;return rd(c,c->phy+o);}
static void pw(void*x,uint32_t o,uint32_t v){struct measure_ctx*c=x;wr(c,c->phy+o,v);}
static void delay(void*x,uint32_t us){struct measure_ctx*c=x;c->s->delay(c->s->base->ctx,us);}
static unsigned enter(void*x){struct measure_ctx*c=x;uint64_t b=c->ctl+0x10000;unsigned changed=!(rd(c,b+0x280)&0x80000000u);
 if(changed)wr(c,b+0x280,rd(c,b+0x280)|0x80000000u);
 wr(c,b+0x208,rd(c,b+0x208)|1u);wr(c,b+0x208,rd(c,b+0x208)^16u);return changed;}
static void leave(void*x,unsigned changed){struct measure_ctx*c=x;uint64_t b=c->ctl+0x10000;
 if(changed)wr(c,b+0x280,rd(c,b+0x280)&0x7fffffffu);
 wr(c,b+0x208,rd(c,b+0x208)&~1u);wr(c,b+0x208,rd(c,b+0x208)^16u);}
static void pulse(void*x){struct measure_ctx*c=x;pw(c,0x50,pr(c,0x50)|0x1000000u);delay(c,1);pw(c,0x50,pr(c,0x50)&~0x1000000u);}
int vendor1848_dram_scan(dfs_native*s,uint64_t h,uint64_t r,unsigned ch,struct vendor1848_scan_result*out){
 if(!out)return -1;
 *out=(struct vendor1848_scan_result){0};
 if(!s||!s->base||!s->base->read||!s->base->write||!s->base->read64||!s->delay||!s->header||s->ref_hz!=24000000||!s->polls||!h||!r||ch>=4)return -1;
 struct measure_ctx c={s,0xf7000000ull+ch*0x1000000ull,0xfe0c0000ull+ch*0x10000ull};
 const dfs_prepare_io*i=s->base;
 if(i->read64(i->ctx,h+32*ch)!=c.ctl||i->read64(i->ctx,h+32*ch+8)!=c.phy||rd(&c,r+108*ch)!=1||rd(&c,r+0x1b4)!=8||rd(&c,r+0x1b0)!=1848)return -1;
 uint64_t t=i->read64(i->ctx,r+0x230);if(!t||rd(&c,t)!=1848)return -1;
 unsigned bank=rd(&c,c.ctl+0x10008)&3u;
 struct vendor1848_voltage v;
 if(vendor1848_voltage_bounds(8,1,0,rd(&c,c.ctl+((uint64_t)bank<<20)+0x50c),&v)||v.current<v.min||v.current>v.max)return -1;
 out->original=v.current;out->low=v.current-(v.current-v.min<100?(v.current-v.min)/10*10:100);
 out->high=v.current+(v.max-v.current<100?(v.max-v.current)/10*10:100);
 out->count=(out->high-out->low)/10+1;
 if(out->count>VENDOR1848_VREF_MAX)return -1;
 adjust_full_io io={{pr,pw,&c},enter,leave,pulse,delay};
 out->stage=1;
 for(unsigned j=0;j<out->count;j++){
  uint32_t actual,rej=0;uint16_t samples[6]={0};uint32_t requested=out->high-10*j;
  int rc=vendor1848_set_voltage(s,8,ch,3,1,requested,&actual);if(rc)return rc;
  /* Original passes NULL for phase0 and a zeroed 12-byte record for phase1. */
  rc=adjust_3af4(&io,8,1848,1,rd(&c,t+0x44),rd(&c,t+0x1ec),0,samples,s->polls,&rej);if(rc)return rc;
  out->rows[j].value=requested;out->rows[j].sample[0]=samples[2];out->rows[j].sample[1]=samples[3];
  out->measured++;if(!samples[2]||!samples[3])out->rejected++;
 }
 out->stage=2;
 int rc=vendor1848_set_voltage(s,8,ch,3,1,out->original,&out->restored);if(rc)return rc;
 out->stage=3;rc=vendor1848_vref_select(out->rows,out->count,1,&out->best);if(rc)return -4;
 out->stage=4;return 0;
}
