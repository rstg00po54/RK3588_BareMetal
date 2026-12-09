#include "system.h"
#include "message.h"
#include "reboot.h"
#include "app_manager.h"
#include "arch/arm64/cpu.h"
#include "arch/arm64/smp_probe.h"
#include "log/log.h"
#include "loader_memory_map.h"
#include "loader_emmc.h"
#include "emmc_erase_window.h"
#include "rockusb/service.h"
#include "shell/shell.h"

#define msg os_log_msg
#define dec os_log_dec

unsigned storage_ready;
#if LOADER_DDR_RESIDENT
uint32_t loader_boot_cookie, loader_boot_limit;
unsigned boot_image_limit(void) {
    return loader_boot_cookie == LM_BOOT_COOKIE && loader_boot_limit == LM_DDR_IMAGE_MAX
               ? loader_boot_limit
               : LM_LOADER_LEGACY_MAX;
}
#elif LOADER_SELF_UPDATE
unsigned boot_image_limit(void) {
    return LM_LOADER_LEGACY_MAX;
}
#endif

void storage_init(void) {
    /* UART Shell、存储与应用的初始化不依赖 USB 主机。 */
    msg("OS eMMC initialization begin\n");
    storage_ready = emmc_probe_identify() == 0;
    if (storage_ready)
        storage_ready = emmc_probe_bus8() == 0;
    if (!storage_ready)
        msg("emmc init or bus width failed\n");
    else
        msg("OS eMMC initialization complete\n");
}
void storage_summary(void) {
    if (!storage_ready || !emmc_probe_card()) {
        msg("eMMC: unavailable; hotload only\n");
        return;
    }
#if EMMC_ERASE_TEST
    unsigned group = emmc_probe_erase_group();
    const struct rk3588_mmc_card *ec = emmc_probe_card();
    if (emmc_erase_user_ok(ec->sectors, group, 0, group)) {
        msg("Erase: full user area (aligned requests)\n");
        dec("Erase group: ", group, " sectors");
    } else
        msg("Erase unavailable: unsupported group geometry\n");
#endif
#if EMMC_WL_SECTORS
    msg("eMMC: full user-area read/write enabled\n");
    dec("Write max sectors/request: ", 128, "");
#if EMMC_WL_DMA_EXT_CSD
    msg("Write policy: ADMA2 EXT_CSD\n");
#endif
#if EMMC_WL_FAST_VERIFY
#if EMMC_WL_TUNED_VERIFY
#if EMMC_WL_CACHE_VERIFY
    msg("Write verification: batch ADMA2 + scoped DCache\n");
#else
    msg("Write verification: batch ADMA2 + paired memory\n");
#endif
#else
    msg("Write verification: batch ADMA2\n");
#endif
#else
    msg("Write verification: sector-by-sector PIO\n");
#endif
#elif defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    msg("eMMC: rl enabled; private 4-sector write test only\n");
    dec("Test start LBA: ", EMMC_WRITE_TEST_LBA, "");
#else
    msg("eMMC: read-only (rl)\n");
#endif
}

int kernel_reboot_prepare(void) {
    if (!app_cpu_ok() || kernel_message_pending())
        return -1;
#if LOADER_DISPLAY
    if (app_display_state() == 1 && resident_display_off()) {
        msg("reboot refused: display shutdown failed; power cycle required\n");
        return -1;
    }
    if (app_display_state() == 3)
        return -1;
#endif
    return 0;
}

int kernel_usb_fault(void) {
#if LOADER_DISPLAY
    if (app_display_state() == 1 && app_cpu_ok())
        (void)resident_display_off();
#endif
    if (!rockusb_stop_after_fault())
        return 0;
    msg("USB unavailable; UART shell active\n");
    storage_summary();
    return 1;
}

static void jump_image(uintptr_t entry) {
    msg("hot update: starting new loader\n");
    __asm__ volatile(
        "dsb sy; ic iallu; dsb sy; isb; mov x0,xzr; mov x1,xzr; br %0" :: "r"(entry)
        : "x0", "x1", "memory");
    __builtin_unreachable();
}

/* All lifecycle operations run here, outside USB and Shell dispatch. */
int kernel_dispatch(void) {
    struct kernel_message m;
    if (!kernel_take_message(&m))
        return 1;
    switch (m.type) {
    case KERNEL_MSG_APP_RUN:
        app_run(m.arg, &storage_ready);
        if (m.source == KERNEL_SOURCE_USB) {
            if (!rockusb_finish_app())
                return kernel_usb_fault();
            shell_prompt();
        } else if (!app_cpu_ok()) {
            msg("app CPU state unsafe; power cycle required\n");
            return 0;
        }
        break;
    case KERNEL_MSG_REBOOT: {
        int active = rockusb_active();
        if (!rockusb_stop_for_reboot())
            return kernel_usb_fault();
        system_reboot();
        /* Reset returned unexpectedly. Preserve the existing fail-closed path. */
        return active ? kernel_usb_fault() : 0;
    }
    case KERNEL_MSG_OS_UPDATE: {
        if (smp_experiment_active()) {
            msg("SMP experiment active: hot jump refused\n");
            return kernel_usb_fault();
        }
        uintptr_t entry = rockusb_prepare_update();
        if (entry)
            jump_image(entry);
        return kernel_usb_fault();
    }
    }
    return 1;
}
