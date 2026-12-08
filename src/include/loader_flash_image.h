#ifndef LOADER_FLASH_IMAGE_H
#define LOADER_FLASH_IMAGE_H
#include <stdint.h>
#include "loader_crc32.h"
#include "loader_memory_map.h"

/* Fixed boot layout; the OS payload limit follows the common DDR/media layout. */
#define LF_IDB_LBA 64u
#define LF_IDB_MAX (2048u + 512u * 1024u)
#define LF_OS_LBA LM_LOADER_SLOT_LBA
#define LF_OS_MAX (512u + LM_DDR_IMAGE_MAX)
#define LF_CONFIRM 0x4653u
#define LF_LOADER 1u
#define LF_OS 2u
#define LF_CAPS 0x33464c55u /* ULF3, little endian */

static inline uint32_t lf_le32(const volatile uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static inline uint32_t lf_rotr(uint32_t x, unsigned n) {
    return (x >> n) | (x << (32u - n));
}
static inline void lf_sha_block(uint32_t h[8], const volatile uint8_t *p) {
    static const uint32_t k[64] = {
        0x428a2f98u,0x71374491u,0xb5c0fbcfu,0xe9b5dba5u,0x3956c25bu,0x59f111f1u,0x923f82a4u,0xab1c5ed5u,
        0xd807aa98u,0x12835b01u,0x243185beu,0x550c7dc3u,0x72be5d74u,0x80deb1feu,0x9bdc06a7u,0xc19bf174u,
        0xe49b69c1u,0xefbe4786u,0x0fc19dc6u,0x240ca1ccu,0x2de92c6fu,0x4a7484aau,0x5cb0a9dcu,0x76f988dau,
        0x983e5152u,0xa831c66du,0xb00327c8u,0xbf597fc7u,0xc6e00bf3u,0xd5a79147u,0x06ca6351u,0x14292967u,
        0x27b70a85u,0x2e1b2138u,0x4d2c6dfcu,0x53380d13u,0x650a7354u,0x766a0abbu,0x81c2c92eu,0x92722c85u,
        0xa2bfe8a1u,0xa81a664bu,0xc24b8b70u,0xc76c51a3u,0xd192e819u,0xd6990624u,0xf40e3585u,0x106aa070u,
        0x19a4c116u,0x1e376c08u,0x2748774cu,0x34b0bcb5u,0x391c0cb3u,0x4ed8aa4au,0x5b9cca4fu,0x682e6ff3u,
        0x748f82eeu,0x78a5636fu,0x84c87814u,0x8cc70208u,0x90befffau,0xa4506cebu,0xbef9a3f7u,0xc67178f2u
    };
    uint32_t w[64];
    for (unsigned i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 |
               (uint32_t)p[4*i+2] << 8 | p[4*i+3];
    for (unsigned i = 16; i < 64; ++i) {
        uint32_t a = w[i-15], b = w[i-2];
        w[i] = w[i-16] + (lf_rotr(a,7)^lf_rotr(a,18)^(a>>3)) + w[i-7] +
               (lf_rotr(b,17)^lf_rotr(b,19)^(b>>10));
    }
    uint32_t a=h[0],b=h[1],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7];
    for (unsigned i=0;i<64;++i) {
        uint32_t t1=z+(lf_rotr(e,6)^lf_rotr(e,11)^lf_rotr(e,25))+((e&f)^(~e&g))+k[i]+w[i];
        uint32_t t2=(lf_rotr(a,2)^lf_rotr(a,13)^lf_rotr(a,22))+((a&b)^(a&c)^(b&c));
        z=g; g=f; f=e; e=d+t1; d=c; c=b; b=a; a=t1+t2;
    }
    h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;
}
static inline void lf_sha256(const volatile uint8_t *p, unsigned n, uint8_t out[32]) {
    uint32_t h[8]={0x6a09e667u,0xbb67ae85u,0x3c6ef372u,0xa54ff53au,
                   0x510e527fu,0x9b05688cu,0x1f83d9abu,0x5be0cd19u};
    uint64_t bits=(uint64_t)n*8u;
    while(n>=64u){lf_sha_block(h,p);p+=64;n-=64;}
    uint8_t tail[128]={0};
    for(unsigned i=0;i<n;++i)tail[i]=p[i];
    tail[n]=0x80;
    unsigned end=n<56u?64u:128u;
    for(unsigned i=0;i<8;++i)tail[end-1u-i]=(uint8_t)(bits>>(8u*i));
    lf_sha_block(h,tail);
    if(end==128u)lf_sha_block(h,tail+64);
    for(unsigned i=0;i<32;++i)out[i]=(uint8_t)(h[i/4]>>(24u-8u*(i%4)));
}
static inline int lf_sha_matches(const volatile uint8_t *p, unsigned n, const volatile uint8_t *digest) {
    uint8_t got[32]; lf_sha256(p,n,got);
    for(unsigned i=0;i<32;++i)if(got[i]!=digest[i])return 0;
    return 1;
}
static inline int lf_image_valid(unsigned kind, const volatile uint8_t *p, unsigned n) {
    if(!p || (n&511u))return 0;
    if(kind==LF_LOADER){
        if(n<2560u||n>LF_IDB_MAX||lf_le32(p)!=0x534e4b52u||lf_le32(p+12)!=1u||
           lf_le32(p+0x78)!=(4u|(((n-2048u)/512u)<<16)))return 0;
        for(unsigned i=0;i<2048u;++i)
            if(i>=4u && !(i>=12u&&i<16u) && !(i>=0x78u&&i<0x7cu) &&
               !(i>=0x90u&&i<0xb0u) && !(i>=0x600u&&i<0x620u) && p[i])return 0;
        return lf_sha_matches(p+2048,n-2048,p+0x90) && lf_sha_matches(p,0x600,p+0x600);
    }
    if(kind==LF_OS){
        if(n<1024u||n>LF_OS_MAX||lf_le32(p)!=0x31424c52u||lf_le32(p+4)!=1u||
           lf_le32(p+8)!=n-512u||lf_le32(p+16)!=0xd5034fdfu||
           lf_le32(p+20)!=loader_crc32(p,20)||lf_le32(p+512)!=0xd5034fdfu)return 0;
        for(unsigned i=24;i<512;++i)if(p[i])return 0;
        return lf_le32(p+12)==loader_crc32(p+512,n-512u);
    }
    return 0;
}
/* Write payload first; the first header sector (magic) is always last. */
static inline unsigned lf_sector_order(unsigned kind, unsigned count, unsigned step) {
    unsigned hdr=kind==LF_LOADER?4u:1u;
    if(step>=count||count<=hdr)return UINT32_MAX;
    return step<count-hdr ? hdr+step : count-1u-step;
}
#endif
