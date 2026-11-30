#!/usr/bin/env python3
"""Host-only orchestration test of the actual live diagnostic functions.
Extract the two functions so UART and ARM sysregs are not compiled on host.
Training/MMR responses are stubs, not DDR hardware simulation.
Run from repository root.
"""
from pathlib import Path
import subprocess, tempfile
s=Path('boot/sram_app/ddr528_second_live.c').read_text()
start=s.index('static int check_mrs(');end=s.index('\n#endif\n#if defined(DDR528_COLD_SIGNATURE)',start)
core=s[start:end]
preamble=r'''
#include <stdio.h>
#include <assert.h>
#include <stdint.h>
#include <setjmp.h>
#include <string.h>
#include "probe528.h"
struct ctx {unsigned post_stage,post_ch;};
static jmp_buf jb;
static struct ctx c;
static unsigned mask, failch, failstage, failmr, inject, calls, lastch, laststage;
static int passed, expected_rc;
static void val(const char *label,uint64_t v){
    if(!strcmp(label,"[POST] passed mask "))mask=(unsigned)v;
    if(!strcmp(label,"[POST] rc "))assert((int32_t)v==expected_rc);
}
static void stats(const struct ctx *x){(void)x;}
static void stop(const char *s){passed=strstr(s,"DIAG PASS")!=NULL;longjmp(jb,1);}
static int fail(unsigned ch,unsigned stage,unsigned mr){
    calls++;lastch=ch;laststage=stage;
    assert(c.post_ch==ch&&c.post_stage==stage);
    return inject&&ch==failch&&stage==failstage&&((stage==2||stage==4)?mr==failmr:1);
}
int cold_train528_ca(const struct cold_io *io,unsigned ch,unsigned polls,struct cold_ca_result *r){
    (void)io;assert(polls==1000);if(fail(ch,1,0))return -2;
    r->passing=0x55500;r->selected=10;r->dfi=17;return 0;
}
int cold_train528_mode8(const struct cold_io *io,unsigned ch,unsigned polls,struct cold_mode8_result *r){
    (void)io;assert(polls==1000);if(fail(ch,3,0))return -2;
    r->period=512;return 0;
}
static int cold_mrr_fragment(const struct cold_io *io,unsigned ch,unsigned rank,unsigned mr,unsigned polls,uint8_t *v){
    (void)io;assert(polls==1000&&rank==1);assert(c.post_stage==2||c.post_stage==4);
    *v=mr==5?0x06:mr==8?0x12:0x5c;
    if(fail(ch,c.post_stage,mr)){if(inject==1)return -2;*v^=1;}
    return 0;
}
'''
main=r'''
static void run(void){mask=0;calls=0;passed=0;c=(struct ctx){0};if(!setjmp(jb))post_second(NULL,&c);}
int main(void){
    run();assert(passed&&mask==15&&calls==40);
    unsigned n=0;const unsigned mrs[]={5,8,12,14};
    for(failch=0;failch<4;failch++)for(failstage=1;failstage<=4;failstage++){
        unsigned count=(failstage==2||failstage==4)?4:1;
        for(unsigned j=0;j<count;j++){
            failmr=mrs[j];inject=1;expected_rc=-2;run();assert(!passed&&mask==((1U<<failch)-1)&&lastch==failch&&laststage==failstage);n++;
            if(count==4&&j){inject=2;expected_rc=-7;run();assert(!passed&&mask==((1U<<failch)-1)&&lastch==failch&&laststage==failstage);n++;}
        }
    }
    printf("post-second orchestration: 4-channel mock PASS, %u injected failures stop PASS; no hardware IO\n",n);
}
'''
with tempfile.TemporaryDirectory() as d:
    p=Path(d)/'test.c';p.write_text(preamble+core+'\n'+main)
    exe=Path(d)/'test'
    subprocess.run(['cc','-std=c11','-O2','-Wall','-Wextra','-Werror','-Iboot/ddr_cold',str(p),'-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
