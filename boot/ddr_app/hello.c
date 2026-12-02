#include "../ddr1848/physical/ddr_app_abi.h"
uint32_t app_main(const struct ddr_app_api *api) {
    if (!api || api->abi != DDR_APP_ABI || api->size < sizeof(*api))
        return 1;
    api->puts("hello from independent ddr application\n");
    return 0;
}
