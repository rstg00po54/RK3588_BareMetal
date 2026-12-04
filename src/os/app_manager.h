#ifndef OS_APP_MANAGER_H
#define OS_APP_MANAGER_H
#include "ddr_app_abi.h"

struct app_slot {
    unsigned size;
    uint32_t crc;
    unsigned runs;
    uint32_t result;
};

void app_init_guards(void);
const struct app_slot *app_get(unsigned id);
const char *app_name(unsigned id);
unsigned app_display_touched(void);
int app_install_image(unsigned id, const volatile uint8_t *src, unsigned size, uint32_t crc);
uintptr_t app_load_begin(unsigned id);
int app_load_finish(unsigned id, unsigned size);
int app_can_run(unsigned id);
void app_run(unsigned id, unsigned *storage_ready);
#if LOADER_DISPLAY
unsigned app_display_state(void);
int resident_display_on(void);
int resident_display_off(void);
#endif
#endif
