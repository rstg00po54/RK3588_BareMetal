#include "rockusb/internal.h"
#include "mmu/diagnostics.h"

/* Primary-core service command dispatch; UART transport and FAT32 are independent. */
static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
static void shell_apps(void) {
    for (unsigned id = 0; id < DDR_APP_COUNT; ++id) {
        raw_text(app_name(id));
        raw_text(app_get(id)->size ? ": loaded\r\n" : ": empty\r\n");
        if (app_get(id)->size) {
            val("app bytes ", app_get(id)->size);
            val("app runs ", app_get(id)->runs);
            val("app last result ", app_get(id)->result);
        }
    }
}
/* Manual short MMU-only probe; production runtime still requires M=C=0. */
static void shell_mmu_test(unsigned cache) {
    uint64_t sctlr;
    if (!hot_cpu_ok() || shell_usb_busy() || !storage_ready || hot_state || hot_jump ||
        app_pending || app_display_touched() || reboot_pending || usb_probe_pending ||
        usb_probe_deadline || usb_retry) {
        raw_text("MMU test refused: busy or incompatible state\r\n");
        return;
    }
    for (unsigned i = 0; i < DDR_APP_COUNT; ++i)
        if (app_get(i)->runs) {
            raw_text("MMU test refused: app has run; reboot first\r\n");
            return;
        }
    if (!mmu_test_cpu_ready(&sctlr))
        return;
#if EMMC_WL_TUNED_VERIFY
    if (cache == 2) {
        if (!read_guards() || !hot_guards() || emmc_probe_cache_test() || !read_guards() ||
            !hot_guards()) {
            storage_ready = 0;
            raw_text("Cache eMMC FAIL; reboot before storage access\r\n");
        } else
            raw_text("Cache eMMC PASS; normal write path unchanged\r\n");
        return;
    }
#endif

    mmu_test_run(cache, sctlr);
}

#if LOADER_DDR_RESIDENT
static int shell_fs_available(void) {
    if (!storage_ready || !hot_cpu_ok() || shell_usb_busy() || hot_state == 1 || hot_jump ||
        app_pending || reboot_pending || usb_probe_pending || usb_probe_deadline) {
        raw_text("FAT32: storage unavailable or busy\r\n");
        return 0;
    }
    return 1;
}
#endif

void shell_command(const char *s) {
    if (!*s)
        return;
#if LOADER_DDR_RESIDENT
    if (fs_command(s, &storage_ready, shell_fs_available))
        return;
#endif
    if (same(s, "help")) {
        raw_text("help | clear | cls | version | status | apps | usb | emmc\r\n"
                 "run app | run emmc | run mipi | mipi | echo <text>\r\n"
#if LOADER_DDR_RESIDENT
                 "mount <LBA> <sectors> | umount | ls | cat <8.3 name>\r\n"
                 "load <trusted DAP1 file> | run app\r\n"
#endif
                 "log info | log debug | log status | reboot | usb regs | usb probe\r\n"
                 "cpu | mmu status | mmu test | cache test\r\n"
#if EMMC_WL_TUNED_VERIFY
                 "cache emmc (read-only DMA verification experiment)\r\n"
#endif
                 "usb fw (read-only DMA firewall snapshot)\r\n"
                 "usb retry8 | usb retry16 | usb retry8free | usb retry16free\r\n"
                 "usb retrybsp (16bit / no freeclk / GRF PIPE status)\r\n"
                 "USB retry only before configuration; free = bit30 set\r\n"
                 "Ctrl-L: clear; Ctrl-C: cancel input\r\n"
#if EMMC_ADMA_FAST
                 "perf | perf raw | perf clear\r\n"
#if EMMC_WL_SECTORS
                 "perf write\r\n"
#endif
#endif
        );
    } else if (same(s, "clear") || same(s, "cls"))
        raw_text("\033[2J\033[H");
    else if (same(s, "version")) {
#ifdef LOADER_BUILD_TAG
        raw_text("rk3588 resident loader; build " LOADER_BUILD_TAG "; app abi 1\r\n");
#else
        raw_text("rk3588 resident loader; app abi 1\r\n");
#endif
    } else if (same(s, "reboot")) {
        if (shell_usb_busy() || reboot_prepare())
            raw_text("reboot refused; USB busy or display error\r\n");
        else
            reboot_pending = 2;
    } else if (same(s, "cpu") || same(s, "mmu status"))
        mmu_cpu_status();
    else if (same(s, "mmu test"))
        shell_mmu_test(0);
    else if (same(s, "cache test"))
        shell_mmu_test(1);
#if EMMC_WL_TUNED_VERIFY
    else if (same(s, "cache emmc"))
        shell_mmu_test(2);
#endif
    else if (same(s, "apps"))
        shell_apps();
    else if (same(s, "usb")) {
        if (usb_mmio_ok)
            usb_diag();
        else
            raw_text("USB registers unavailable\r\n");
    } else if (same(s, "usb probe")) {
        if (!usb_service || usb_probe_pending || usb_probe_deadline || shell_usb_busy() ||
            hot_state || app_pending || reboot_pending)
            raw_text("USB probe unavailable/busy\r\n");
        else {
            usb_probe_pending = 1;
            raw_text("USB SOF probe requested (100 ms)\r\n");
        }
    } else if (same(s, "usb fw")) {
        if (!usb_mmio_ok || !hot_cpu_ok() || shell_usb_busy())
            raw_text("USB firewall snapshot unavailable/busy\r\n");
        else
            usb_dma_firewall();
    } else if (same(s, "usb regs")) {
        if (usb_mmio_ok)
            usb_reg_compare();
        else
            raw_text("USB registers unavailable\r\n");
    } else if (same(s, "usb retry8") || same(s, "usb retry16") || same(s, "usb retry8free") ||
               same(s, "usb retry16free") || same(s, "usb retrybsp")) {
        if (LOADER_USB_LEGACY || !usb_mmio_ok || config4 || config_reported || S.bulk_phase ||
            hot_state || hot_jump || app_pending || app_display_touched() || reboot_pending)
            raw_text(
                "USB retry refused: configured/busy or display attempted; cold boot required\r\n");
        else {
            usb_retry = (same(s, "usb retry8") || same(s, "usb retry8free")) ? 8u : 16u;
            if (same(s, "usb retry8free") || same(s, "usb retry16free"))
                usb_retry |= 256u;
            if (same(s, "usb retrybsp"))
                usb_retry |= 512u;
            raw_text("USB pre-configuration retry requested\r\n");
        }
    } else if (same(s, "log info")) {
        loader_log_verbose = 0;
        raw_text("Log: info\r\n");
    } else if (same(s, "log debug")) {
        loader_log_verbose = 1;
        raw_text("Log: debug\r\n");
    } else if (same(s, "log status"))
        raw_text(loader_log_verbose ? "Log: debug\r\n" : "Log: info\r\n");
#if EMMC_ADMA_FAST
    else if (same(s, "perf"))
        perf_show();
    else if (same(s, "perf raw"))
        perf_raw();
#if EMMC_WL_SECTORS
    else if (same(s, "perf write"))
        perf_write_show();
#endif
    else if (same(s, "perf clear"))
        perf_clear();
#endif
    else if (same(s, "status") || same(s, "emmc")) {
        msg(config4 ? "USB: configured\n" : "USB: not configured\n");
        storage_summary();
        const struct rk3588_mmc_card *card = emmc_probe_card();
        if (storage_ready && card) {
            dec("Capacity: ", card->capacity_bytes / 1048576u, " MiB");
            emmc_log_summary();
        }
    } else if (same(s, "run app") || same(s, "run emmc") || same(s, "run mipi") ||
               same(s, "mipi")) {
        if (shell_usb_busy()) {
            raw_text("usb busy; retry when idle\r\n");
            return;
        }
        unsigned id = same(s, "run app") ? 0 : same(s, "run emmc") ? 2 : 1;
        app_run(id, &storage_ready);
    } else if (s[0] == 'e' && s[1] == 'c' && s[2] == 'h' && s[3] == 'o' && s[4] == ' ') {
        raw_text(s + 5);
        raw_text("\r\n");
    } else
        raw_text("unknown command; type help\r\n");
}
