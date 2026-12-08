#include "loader_flash_image.h"
#include "loader_emmc.h"

/* Only called from the SRAM command service. No write during preflight. */
int loader_flash_prepare(unsigned kind, const volatile uint8_t *image, unsigned size) {
    uint8_t probe[512];
    if(!lf_image_valid(kind,image,size) || emmc_probe_identify())return -1;
    const struct rk3588_mmc_card *card=emmc_probe_card();
    unsigned lba=kind==LF_LOADER?LF_IDB_LBA:LF_OS_LBA;
    unsigned count=size/512u;
    if(!card || !(card->ocr&0x40000000u) || (card->ext_csd[179]&7u) ||
       (card->ext_csd[33]&1u) || lba>=card->sectors || count>card->sectors-lba)
        return -1;
    if(emmc_probe_read_lba(lba,probe)||emmc_probe_read_lba(lba+count-1u,probe))
        return -1;
    return 0;
}
int loader_flash_step(unsigned kind,const volatile uint8_t *image,unsigned size,unsigned step) {
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
    unsigned count=size/512u, index=lf_sector_order(kind,count,step);
    unsigned limit=kind==LF_LOADER?LF_IDB_MAX:kind==LF_OS?LF_OS_MAX:0;
    if(!limit||size>limit||index>=count)return -1;
    unsigned lba=(kind==LF_LOADER?LF_IDB_LBA:LF_OS_LBA)+index;
    uint8_t data[512],verify[512];
    for(unsigned i=0;i<512;++i)data[i]=image[index*512u+i];
    if(emmc_probe_write_boot_sector(lba,data)||emmc_probe_read_lba(lba,verify))return -1;
    for(unsigned i=0;i<512;++i)if(data[i]!=verify[i])return -1;
    return 0;
#else
    (void)kind;(void)image;(void)size;(void)step;
    return -1;
#endif
}
