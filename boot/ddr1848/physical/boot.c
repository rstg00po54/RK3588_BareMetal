#include <stdint.h>
#include "vendor1848_main.h"
#include "vendor1848_tempmap.h"
#include "access.h"
extern int probe32(uint64_t,uint32_t *),probe_store32(uint64_t,uint32_t);
#define UART 0xfeb50000ull
#define WS ((uint64_t)(uintptr_t)workspace)
#define H (WS+SRAM_H_OFF)
#define B (WS+SRAM_R_OFF)
#define POLLS 100000u
static unsigned char workspace[SRAM_WORK_SIZE] __attribute__((aligned(16)));
static struct vendor1848_main_result result;
static uint64_t last_a;
static uint32_t last_v,reads,writes;
static unsigned stage,channel,sub,approved,pending,reporting;
static uint32_t dsu_saved[4];
static dfs_native native;
static void put(char c){uint32_t v;for(unsigned i=0;i<100000;i++){if(!probe32(UART+0x14,&v))return;if(v&32){(void)probe_store32(UART,(unsigned char)c);return;}}}
static void msg(const char*s){while(*s){if(*s=='\n')put('\r');put(*s++);}}
static void val(const char*s,uint64_t v){msg(s);for(int i=60;i>=0;i-=4)put("0123456789abcdef"[(v>>i)&15]);msg("\n");}
static _Noreturn void halt(void){for(;;)__asm__ volatile("wfe");}
static int restore(void){for(unsigned j=0;j<4;j++)if(pending&(1u<<j)){uint32_t x;uint64_t a=0xfe0100f0ull+4*j;if(probe_store32(a,dsu_saved[j])&&probe32(a,&x)&&x==dsu_saved[j])pending&=~(1u<<j);}return pending?-1:0;}
static _Noreturn void stop(const char*why,int rc){msg(why);msg("\n");val("rc ",(uint32_t)rc);val("stage ",result.stage);val("prefix ",result.prefix.stage);val("first ",result.prefix.cold.first.stage);val("second ",result.prefix.cold.second.stage);val("tempmap ",result.tempmap.stage);val("channel ",result.ch);if(result.ch<4)val("late ",result.late[result.ch].stage);val("helper ",native.last_failed);val("address ",last_a);val("value ",last_v);val("reads ",reads);val("writes ",writes);if(restore())msg("DSU RESTORE FAIL\n");msg("POWER CYCLE REQUIRED\n");halt();}
void boot_fatal(uint64_t e,uint64_t l,uint64_t f){if(!reporting++){msg("FATAL EL3\n");val("ESR ",e);val("ELR ",l);val("FAR ",f);val("address ",last_a);}halt();}
static uint32_t raw_read(uint64_t a){uint32_t v;last_a=a;if(!probe32(a,&v))stop("READ ABORT",-1);last_v=v;return v;}
static void raw_write(uint64_t a,uint32_t v){last_a=a;last_v=v;if(!probe_store32(a,v))stop("WRITE ABORT",-1);}
static void progress(void){unsigned s=result.stage,c=result.ch,p=0;if(s==V1848_MAIN_PREFIX)p=result.prefix.stage;else if(s==V1848_MAIN_TEMPMAP)p=result.tempmap.stage;else if(s==V1848_MAIN_LATE&&c<4)p=result.late[c].stage;if(s!=stage||c!=channel||p!=sub){stage=s;channel=c;sub=p;val("STAGE ",s);val("CH ",c);val("SUB ",p);}}
static int in_ws(uint64_t a){return !(a&3)&&a>=WS&&a-WS<=sizeof workspace-4;}
static uint32_t rd(void*x,uint64_t a){(void)x;if(in_ws(a))return *(volatile uint32_t *)(uintptr_t)a;progress();last_a=a;if(!vendor1848_mmio_allowed(a,0))stop("DENIED READ",-1);reads++;return raw_read(a);}
static void wr(void*x,uint64_t a,uint32_t v){(void)x;if(in_ws(a)){*(volatile uint32_t *)(uintptr_t)a=v;return;}progress();last_a=a;last_v=v;if(!vendor1848_mmio_allowed(a,1))stop("DENIED WRITE",-1);writes++;raw_write(a,v);}
static uint64_t rq(void*x,uint64_t a){if(!in_ws(a)||a-WS>sizeof workspace-8){last_a=a;stop("DENIED SRAM64",-1);}uint64_t lo=rd(x,a),hi=rd(x,a+4);return lo|(hi<<32);}
static uint64_t counter(void){uint64_t x;__asm__ volatile("isb; mrs %0, CNTPCT_EL0":"=r"(x));return x;}
static int moves(void){uint64_t t=counter();for(unsigned j=0;j<10000;j++)if(counter()!=t)return 1;return 0;}
static void timer(void){uint64_t hz=24000000;__asm__ volatile("msr cntfrq_el0,%0; isb"::"r"(hz):"memory");if(!moves()){static const unsigned off[]={4,0x14,0x18,8,4};static const uint32_t v[]={0,~0u,~0u,0,1};for(unsigned i=0;i<5;i++)raw_write(0xfd8c8000ull+off[i],v[i]);}if(!moves())stop("TIMER STOP",-1);msg("TIMER PASS\n");}
static void delay(void*x,uint32_t us){(void)x;uint64_t t=counter(),n=(uint64_t)us*24;for(unsigned i=0;i<10000000;i++)if(counter()-t>=n)return;stop("TIMER TIMEOUT",-1);}
static int temp_ok(uint64_t a){return approved&&result.stage==V1848_MAIN_WALK&&!(a&3)&&(a>>33)<4&&(a&0x1ffffffffull)<64;}
static uint32_t dr(void*x,uint64_t a){(void)x;if(!temp_ok(a)){last_a=a;stop("DENIED TEMP DRAM READ",-1);}return raw_read(a);}
static void dw(void*x,uint64_t a,uint32_t v){(void)x;if(!temp_ok(a)){last_a=a;stop("DENIED TEMP DRAM WRITE",-1);}raw_write(a,v);}
static const dfs_prepare_io io={0,rd,wr,rq,0},dram={0,dr,dw,0,0};
static int approve(void*x,uint64_t h,uint64_t r,const struct vendor1848_50bc_result *m){(void)x;uint32_t g[27],c[3],p[2][2]={{0}};if(h!=H||r!=B||m->stage!=7||m->type_rank!=0x4000f000u)return -1;for(unsigned i=0;i<3;i++)c[i]=rd(0,r+0x1b0+4*i);for(unsigned ch=0;ch<4;ch++){for(unsigned i=0;i<27;i++)g[i]=rd(0,r+108*ch+4*i);if(vendor1848_pack1174(g,c,ch,p[ch/2]))return -1;if(raw_read(0xfe00000cull+0x2000*ch)!=0x40)return -2;}for(unsigned i=0;i<4;i++){uint32_t got=raw_read(0xfd58a208ull+4*i);val("TEMP MAP ",got);if(got!=p[i/2][i%2]){val("EXPECTED ",p[i/2][i%2]);return -2;}}approved=1;msg("TEMP MAP READBACK PASS\n");return 0;}
static void cold(void){for(unsigned j=0;j<4;j++)if(raw_read(0xfd58a208ull+4*j))stop("NOT COLD MAP",-1);if((raw_read(0xf7010014ull)&7)||raw_read(0xfd8d8110ull))stop("NOT COLD CTL",-1);for(unsigned j=0;j<4;j++){uint64_t p=0xfd800000ull+0x4000*j;if(raw_read(p)!=0x8073||raw_read(p+4)!=1||raw_read(p+0x20)!=0x8073||raw_read(p+0x24)!=1)stop("NOT COLD PLL",-1);dsu_saved[j]=raw_read(0xfe0100f0ull+4*j);if(dsu_saved[j]!=0xffff)stop("NOT COLD DSU",-1);}msg("COLD PASS\n");for(unsigned j=0;j<4;j++){pending|=1u<<j;raw_write(0xfe0100f0ull+4*j,0);}for(unsigned j=0;j<4;j++)if(raw_read(0xfe0100f0ull+4*j))stop("DSU READBACK FAIL",-1);msg("DSU PASS\n");}
/* Read-only probes: distinguish final map, CE24 and DSU restoration.
 * A recovered data abort is diagnostic, not evidence of usable DRAM. */
static __attribute__((noinline)) void final_probe(void){
 static const uint32_t a[]={0,0x02000000,0x10000000,0x80000000};
 for(unsigned k=0;k<4;k++){
  uint32_t x;uint64_t e=0;
  int ok=probe32(a[k],&x);
  if(!ok)__asm__ volatile("mrs %0, esr_el3":"=r"(e));
  val("ADDR ",a[k]);val(ok?"DATA ":"ABORT ESR ",ok?x:e);
 }
}
static void low_test(void){static const uint64_t a[]={0x02000000ull,0x04000000ull,0x08000000ull,0x80000000ull};for(unsigned k=0;k<4;k++){(void)raw_read(a[k]);(void)raw_read(a[k]+4092);}for(unsigned round=0;round<3;round++){for(unsigned k=0;k<4;k++)for(unsigned j=0;j<1024;j++){uint32_t v=0x1848a5a5u^(uint32_t)a[k]^(j*0x10204081u);if(round==1)v=~v;if(round==2)v=(j&1)?0x55555555u:0xaaaaaaaau;raw_write(a[k]+4*j,v);}for(unsigned k=0;k<4;k++)for(unsigned j=0;j<1024;j++){uint32_t v=0x1848a5a5u^(uint32_t)a[k]^(j*0x10204081u);if(round==1)v=~v;if(round==2)v=(j&1)?0x55555555u:0xaaaaaaaau;if(raw_read(a[k]+4*j)!=v){val("EXPECTED ",v);stop("LOW DDR MISMATCH",-1);}}val("LOW DDR ROUND PASS ",round);}}
void boot_main(void){static const struct {uint64_t a;uint32_t v;} init[]={{0xfd5f4000ull,0x0ff00880},{0xfd5f800cull,0x0ff00aa0},{UART+0xc,0x83},{UART,1},{UART+4,0},{UART+0xc,3},{UART+0x98,1},{UART+4,0},{UART+8,7}};for(unsigned j=0;j<sizeof init/sizeof init[0];j++)if(!probe_store32(init[j].a,init[j].v))halt();msg("DDR1848 GCC DIRECT V3\n");timer();cold();native=(dfs_native){&io,delay,0,24000000,POLLS,0};int rc=vendor1848_main(&native,WS,sizeof workspace,&dram,approve,0,&result);if(rc)stop("DDR1848 INIT FAIL",rc);approved=0;msg("BB34 MAP PASS\n");val("CAPACITY FROM GEOMETRY ",result.map.capacity);final_probe();rc=main_final_registers(&native,H);if(rc)stop("CE24 FAIL",rc);msg("CE24 PASS\n");final_probe();/* V2 showed restore revokes DRAM access. Test first; restore before halt, never hand off this temporary state. */low_test();msg("DDR1848 PRE-RESTORE MEMORY PASS\n");if(restore())stop("DSU RESTORE FAIL",-1);msg("DSU RESTORED\n");final_probe();stop("DDR1848 DIAGNOSTIC COMPLETE; NO HANDOFF",0);}
