#ifndef RK3588_USB2_HW_H
#define RK3588_USB2_HW_H
#include <stdint.h>

/* Only OTG0 peripheral, USB2 HS/FS. The caller owns DMA buffers and EPs.
 * Callbacks keep the controller MMIO, timer and UART logging consistent
 * with the resident loader. No dependency on the RockUSB protocol. */
struct rk3588_usb2_io {
    uint32_t (*read)(unsigned);
    void (*write)(unsigned, uint32_t);
    uint32_t (*soc_read)(uintptr_t);
    void (*soc_mask)(uintptr_t, uint32_t, uint32_t);
    void (*delay_ms)(unsigned);
    int (*halt)(void);
    int (*device_reset)(void);
    void (*log)(const char *);
    void (*value)(const char *, uint64_t); /* failures: always visible */
    void (*debug_value)(const char *, uint64_t); /* optional successful register detail */
};

int rk3588_usb2_hw_init(const struct rk3588_usb2_io *io,
                       unsigned width, unsigned freeclk,
                       unsigned grf_phystatus);
#endif
