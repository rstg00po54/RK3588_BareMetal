#ifndef RK3588_DISPLAY_H
#define RK3588_DISPLAY_H
#include <stdint.h>
#include <stddef.h>
#define RK3588_CRU_BASE UINT32_C(0xfd7c0000)
#define RK3588_VOP_BASE UINT32_C(0xfdd90000)
#define RK3588_VOP_GRF_BASE UINT32_C(0xfd5a4000)
#define RK3588_DSI0_BASE UINT32_C(0xfde20000)
#define RK3588_DSI1_BASE UINT32_C(0xfde30000)
#define RK3588_DCPHY0_BASE UINT32_C(0xfeda0000)
#define RK3588_DCPHY1_BASE UINT32_C(0xfedb0000)
#define RK3588_DCPHY0_GRF_BASE UINT32_C(0xfd5e8000)
#define RK3588_DCPHY1_GRF_BASE UINT32_C(0xfd5ec000)
/* DSI2, NOT older DW DSI. Source: upstream dw-mipi-dsi2.c. */
enum
{
    DSI2_POWER = 0x000c,
    DSI2_RESET = 0x0010,
    DSI2_MODE_CONTROL = 0x0018,
    DSI2_MODE_STATUS = 0x001c,
    DSI2_CORE_STATUS = 0x0020,
    DSI2_PHY_MODE = 0x0100,
    DSI2_PHY_CLOCK = 0x0104
};
/* Board adapter must guarantee mapped Device memory, powered APB and
 * fault-safe reads. Return nonzero on read failure. No blind scan. */
typedef int (*display_read32)(void *ctx, uintptr_t addr, uint32_t *value);
typedef void (*display_report)(void *ctx, const char *name, uintptr_t addr, uint32_t value, int rc);
/* Explicit authorization: ready != 0 only once clocks and domain verified. */
int rk3588_dsi_snapshot(unsigned port, int ready, display_read32 read, display_report report,
                        void *ctx);
#endif
