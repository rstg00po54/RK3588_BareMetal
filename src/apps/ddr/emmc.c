#include "../../include/ddr_app_abi.h"
uint32_t app_main(const struct ddr_app_api *api) {
    if (!api || api->abi != DDR_APP_ABI || api->size < sizeof(*api))
        return 1;
    uint8_t data[512];
    api->puts("emmc read-only application: read lba0 and lba1\n");
    if (api->read_lba(0, data) || data[510] != 0x55 || data[511] != 0xaa)
        return 2;
    if (api->read_lba(1, data))
        return 3;
    const char sig[] = "EFI PART";
    for (unsigned i = 0; i < 8; ++i)
        if (data[i] != (uint8_t)sig[i])
            return 4;
    api->puts("protective mbr and gpt signature pass\n");
    return 0;
}
