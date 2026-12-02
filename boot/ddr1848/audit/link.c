#include "vendor1848_main.h"
/* Link-only root: callable with a model, never a hardware boot entry. */
__attribute__((used, aligned(16))) unsigned char workspace[SRAM_WORK_SIZE];
struct vendor1848_main_result result;
int audit(dfs_native *s, const dfs_prepare_io *d, vendor1848_map_approve f, void *c) {
    int rc = vendor1848_main(s, (uintptr_t)workspace, sizeof workspace, d, f, c, &result);
    if (rc)
        return rc;
    return main_final_registers(s, (uintptr_t)workspace + SRAM_H_OFF);
}
