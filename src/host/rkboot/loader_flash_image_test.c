#include "loader_flash_image.h"
#include <stdio.h>
#include <string.h>
static void put32(uint8_t *p,uint32_t v){for(unsigned i=0;i<4;++i)p[i]=(uint8_t)(v>>(8*i));}
int main(void){
    uint8_t got[32],a[2560]={0};
    const uint8_t expect[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,
                              0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
    lf_sha256((const uint8_t *)"abc",3,got);
    if(memcmp(got,expect,32))return 1;
    put32(a,0x534e4b52u);put32(a+12,1);put32(a+0x78,4|(1u<<16));a[2048]=1;
    lf_sha256(a+2048,512,a+0x90);lf_sha256(a,0x600,a+0x600);
    if(!lf_image_valid(LF_LOADER,a,sizeof a))return 2;
    a[2048]^=1;if(lf_image_valid(LF_LOADER,a,sizeof a))return 3;
    a[2048]^=1;a[16]=1;if(lf_image_valid(LF_LOADER,a,sizeof a))return 4;
    memset(a,0,sizeof a);
    put32(a,0x31424c52u);put32(a+4,1);put32(a+8,512);put32(a+16,0xd5034fdfu);put32(a+512,0xd5034fdfu);
    put32(a+12,loader_crc32(a+512,512));put32(a+20,loader_crc32(a,20));
    if(!lf_image_valid(LF_OS,a,1024))return 5;
    a[513]^=1;if(lf_image_valid(LF_OS,a,1024))return 6;
    if(lf_sector_order(LF_LOADER,6,0)!=4||lf_sector_order(LF_LOADER,6,1)!=5||
       lf_sector_order(LF_LOADER,6,2)!=3||lf_sector_order(LF_LOADER,6,5)!=0||
       lf_sector_order(LF_OS,3,0)!=1||lf_sector_order(LF_OS,3,2)!=0||
       lf_sector_order(LF_OS,3,3)!=UINT32_MAX)return 7;
    /* Regression: normal OS images larger than the old 64 KiB limit,
     * including the extra RLB1 header sector, must validate. */
    enum { payload = 72 * 1024 + 512 };
    static uint8_t large[payload + 512];
    put32(large,0x31424c52u);put32(large+4,1);put32(large+8,payload);
    put32(large+16,0xd5034fdfu);put32(large+512,0xd5034fdfu);
    put32(large+12,loader_crc32(large+512,payload));
    put32(large+20,loader_crc32(large,20));
    if(!lf_image_valid(LF_OS,large,sizeof large))return 8;
    large[sizeof large-1]^=1;
    if(lf_image_valid(LF_OS,large,sizeof large))return 9;
    if(LF_OS_MAX!=LM_DDR_IMAGE_MAX+512u ||
       LF_OS_MAX>LM_STAGE_SPAN ||
       LF_OS_LBA+LF_OS_MAX/512u>LM_LOADER_SLOT_END ||
       lf_image_valid(LF_OS,large,LF_OS_MAX+512u))return 10;
    puts("FLASH IMAGE MODEL PASS");return 0;
}
