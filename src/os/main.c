#include "arch/arm64/cpu.h"
#include "arch/arm64/timer.h"
#include "arch/arm64/smp_probe.h"
#include "kernel/system.h"
#include "kernel/app_manager.h"
#include "log/log.h"
#include "loader_log.h"
#include "loader_memory_map.h"
#include "rockusb/service.h"
#include "shell/shell.h"

/* The primary CPU owns the system lifecycle. USB is only a polled service. */
void os_main(void) {
    shell_raw_text("\r\n================= RK3588 OS =================\r\n");
    os_log_reset();
#ifdef LOADER_BUILD_TAG
    os_log_msg("Build tag: " LOADER_BUILD_TAG "\n");
#endif
    os_log_msg("OS: started in DDR\n");
    if (loader_log_verbose) {
        extern const unsigned char _start[];
        os_log_val("OS entry ", (uintptr_t)_start);
        os_log_dec("Image upload capacity: ", LM_LOADER_IMAGE_MAX, " bytes");
        os_log_dec("Persistent boot capacity: ", boot_image_limit(), " bytes");
    }
    if (!timer_init())
        return;
    int captured = rockusb_capture_entry();
    storage_init();
    app_init_guards();
    barrier();
    enum rockusb_result result = captured ? rockusb_start() : ROCKUSB_FAULT;

    for (;;) {
        if (result == ROCKUSB_FAULT) {
            if (!kernel_usb_fault())
                return;
        } else if (result == ROCKUSB_OFFLINE) {
            os_log_msg("USB unavailable; UART shell active\n");
            storage_summary();
        }

        smp_async_poll();
        result = rockusb_poll();
        if (result != ROCKUSB_OK)
            continue;
        /* A completed USB operation has priority over reading a new UART command. */
        if (!kernel_dispatch())
            return;
        int command = shell_poll(rockusb_busy(), shell_command);
        if (!kernel_dispatch())
            return;
        if (command)
            shell_prompt();
    }
}
