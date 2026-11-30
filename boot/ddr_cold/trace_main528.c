#include "second528.h"
#include "post528_50bc.h"
#include <stdio.h>
#include <inttypes.h>
#include <assert.h>
struct reg {uintptr_t a;uint32_t v;};
struct mock {struct reg r[2048];unsigned n,nw,phase;struct probe528_result *probe;struct first528_result *second;};
static uint32_t get(struct mock *m,uintptr_t a){for(unsigned j=0;j<m->n;j++)if(m->r[j].a==a)return m->r[j].v;return 0;}
static void set(struct mock *m,uintptr_t a,uint32_t v){unsigned j=0;while(j<m->n&&m->r[j].a!=a)j++;if(j==m->n){assert(m->n<2048);m->n++;}m->r[j]=(struct reg){a,v};}
static uint32_t rd(void *ctx,uintptr_t a){struct mock*m=ctx;uint32_t v=get(m,a);
    enum first528_stage st=m->phase==1&&m->probe->stage==P528_FIRST?m->probe->first.stage:m->phase==2?m->second->stage:F528_NONE;
    if(a>=0xf7000000UL&&a<0xfb000000UL){unsigned ch=(a-0xf7000000UL)/0x1000000UL,o=(a-0xf7000000UL)%0x1000000UL;uintptr_t c=0xf7010000UL+ch*0x1000000UL,p=0xfe0c0000UL+ch*0x10000UL;
        if(o==0x10c84)return 1;
        if(o==0x10080)return v&0x7fffffffU;
        if(o==0x10090)return 0x10000;
        if(o==0x10514)return st==F528_SWITCH?!(get(m,c+0x510)&0x20):1;
        if(o==0x10014)return 1;
        if(o==0x10094){unsigned mr=(get(m,c+0x84)>>8)&255,rank=(get(m,c+0x80)>>4)&3,d=(get(m,p+0xa2c)>>6)&31;
            if(mr==12)return rank==2?0:d>=8&&d<=18&&!(d&1)?0x5c:0;
            if(mr==14)return 0x5d;
            if(mr==8)return 0x12;
            if(mr==5)return 1;
            return 0;
        }
    }
    if(a>=0xfe0c0000UL&&a<0xfe100000UL){unsigned o=a&65535;if(o==0xb4)return 0x5dfc01ff;if(o==0x3cc)return 1;if(o==0xa24&&(v&1))return v|2;if(o>=0x1f0&&o<=0x254)return o==0x254?0:0x00e000d8;}
    if(a>=0xfd800000UL&&a<0xfd810000UL&&(a-0xfd800000UL)%0x4000==0x18)return 0x8000;
    return v;
}
static void wr(void *ctx,uintptr_t a,uint32_t v){struct mock*m=ctx;printf("%08" PRIxPTR " %08" PRIx32 "\n",a,v);m->nw++;set(m,a,v);}
static void delay(void*ctx,unsigned us){(void)ctx;(void)us;}
int main(void){struct probe528_result p;struct first528_result s;struct mock m={.probe=&p,.second=&s};struct cold_io i={&m,rd,wr,delay};
 wr(&m,0xfd586300,0);wr(&m,0xfd587240,0);
 m.phase=1;int rc=cold_probe528(&i,4,&p);fprintf(stderr,"probe rc=%d stage=%u first=%u ch=%u writes=%u\n",rc,p.stage,p.first.stage,p.ch,m.nw);if(rc)return 1;
 m.phase=2;rc=cold_second528(&i,4,&p,&s);fprintf(stderr,"second rc=%d stage=%u ch=%u writes=%u\n",rc,s.stage,s.ch,m.nw);if(rc)return 1;
 m.phase=3;for(unsigned ch=0;ch<4;ch++){struct cold_ca_result ca;struct cold_mode8_result m8;rc=cold_train528_ca_hold(&i,ch,4,&ca);if(!rc)rc=cold_train528_mode8_held(&i,ch,4,&m8);fprintf(stderr,"post ch=%u rc=%d writes=%u\n",ch,rc,m.nw);if(rc)return 1;
 uintptr_t a=0xfe0c0000UL+ch*0x10000UL;wr(&m,a+0xafc,(rd(&m,a+0xafc)&0xfffff800U)|(rd(&m,a+0xb4)>>21));wr(&m,a+0xb4,rd(&m,a+0xb4)|0x20000);wr(&m,a+0xb4,rd(&m,a+0xb4)&~0x20000U);}
 uint8_t mr5;extern int cold_mrr_fragment(const struct cold_io*,unsigned,unsigned,unsigned,unsigned,uint8_t*);rc=cold_mrr_fragment(&i,0,1,5,4,&mr5);if(rc)return 1;
 struct lp4x_geo geo[4];for(unsigned ch=0;ch<4;ch++)geo[ch]=p.channel[ch].geometry;
 rc=post528_50bc_reference(&i,geo,4);fprintf(stderr,"50bc rc=%d writes=%u\n",rc,m.nw);return rc!=0;
}
