#include "shell.h"
#include "arch/arm64/cpu.h"
#include "kernel/system.h"
#include "kernel/message.h"
#include "kernel/app_manager.h"
#include "rockusb/service.h"
#include "loader_emmc.h"
#include "loader_log.h"
#include "log/log.h"
#include "fs/fat32_service.h"

#define raw_text shell_raw_text
#define msg os_log_msg
#define val os_log_val
#define dec os_log_dec
#include "mmu/diagnostics.h"
#include "arch/arm64/smp_probe.h"

/* Primary-core service command dispatch; UART transport and FAT32 are independent. */
static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
static int prefix(const char *s, const char *p) {
    while (*p)
        if (*s++ != *p++)
            return 0;
    return 1;
}
/* Strict decimal arguments, bounded before multiplication. */
static int smp_number(const char **p, unsigned *v) {
    const char *s = *p;
    while (*s == ' ')
        ++s;
    unsigned n = 0;
    if (*s < '0' || *s > '9')
        return 0;
    while (*s >= '0' && *s <= '9') {
        unsigned d = (unsigned)(*s++ - '0');
        if (n > (100000u - d) / 10u)
            return 0;
        n = n * 10u + d;
    }
    *p = s;
    *v = n;
    return 1;
}

static void shell_smp_submit(const char *s) {
    unsigned cpu, n, fn;
    if (!smp_number(&s, &cpu) || *s != ' ')
        goto usage;
    while (*s == ' ')
        ++s;
    if (prefix(s, "sum ")) {
        fn = 0u;
        s += 4;
    } else if (prefix(s, "csum ")) {
        fn = 2u;
        s += 5;
    } else if (prefix(s, "square ")) {
        fn = 3u;
        s += 7;
    } else
        goto usage;
    if (!smp_number(&s, &n))
        goto usage;
    while (*s == ' ')
        ++s;
    if (*s || cpu < 1u || cpu > 7u || !n ||
        n > (fn == 0u ? 100000u : 1024u))
        goto usage;
    if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched()) {
        raw_text("SMP submit refused: busy or display touched\r\n");
        return;
    }
    if (!smp_experiment_active())
        smp_start();
    smp_async_submit(cpu, fn, n);
    return;
usage:
    raw_text("usage: smp submit <1-7> <sum|csum|square> <n>\r\n"
             "sum: 1-100000; csum/square: 1-1024\r\n");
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
    if (smp_experiment_active() || !app_cpu_ok() || !storage_ready || app_display_touched() ||
        kernel_message_pending() || !rockusb_mmu_available()) {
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
        if (!rockusb_buffers_ok() || emmc_probe_cache_test() || !rockusb_buffers_ok()) {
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
    if (!storage_ready || !app_cpu_ok() || kernel_message_pending() ||
        !rockusb_storage_available()) {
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
    if (rockusb_shell_command(s))
        return;
    if (same(s, "help")) {
        raw_text("help | clear | cls | version | status | apps | usb | emmc\r\n"
                 "run app | run emmc | run mipi | mipi | echo <text>\r\n"
#if LOADER_DDR_RESIDENT
                 "mount <LBA> <sectors> | umount | ls | cat <8.3 name>\r\n"
                 "load <trusted DAP1 file> | run app\r\n"
#endif
                 "log info | log debug | log status | reboot\r\n"
                 "usb regs | usb probe\r\n"
                 "cpu | smp info | smp start | smp status | smp test | smp icache | smp clocks | smp diag | smp speed | smp stack | smp jobs | smp async | smp async status | smp mmu | smp atomic | smp lock | smp pool | smp gic | mmu status | cache test\r\n"
#if EMMC_WL_TUNED_VERIFY
                 "cache emmc (read-only DMA verification experiment)\r\n"
#endif
                 "smp submit <1-7> <sum|csum|square> <n>\r\n"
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
        if (rockusb_busy() || !rockusb_can_reboot() || kernel_reboot_prepare() ||
            !kernel_post_message(KERNEL_MSG_REBOOT, KERNEL_SOURCE_SHELL, 0))
            raw_text("reboot refused; USB busy or display error\r\n");
    } else if (same(s, "cpu") || same(s, "mmu status"))
        mmu_cpu_status();
    else if (same(s, "smp info"))
        smp_info();
    else if (same(s, "smp status"))
        smp_status();
    else if (same(s, "smp clocks"))
        smp_clocks();
    else if (same(s, "smp gic")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP GIC refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_gic_info();
        }
    } else if (same(s, "smp pool")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP pool refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_pool_test();
        }
    } else if (same(s, "smp lock")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP lock refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_lock_test();
        }
    } else if (same(s, "smp atomic")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP atomic refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_atomic_test();
        }
    } else if (same(s, "smp mmu")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP MMU refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_mmu_test();
        }
    } else if (prefix(s, "smp submit "))
        shell_smp_submit(s + 11);
    else if (same(s, "smp async status"))
        smp_async_status();
    else if (same(s, "smp async")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP async refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_async_test();
        }
    } else if (same(s, "smp jobs")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP jobs refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_jobs_test();
        }
    } else if (same(s, "smp stack")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP stack refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_stack_test();
        }
    } else if (same(s, "smp speed")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP speed refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_speed_trial();
        }
    } else if (same(s, "smp diag")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP diag refused: busy or display touched\r\n");
        else {
            if (!smp_experiment_active())
                smp_start();
            smp_clocks();
            smp_test();
            smp_icache_test();
            smp_test();
        }
    }
    else if (same(s, "smp test") || same(s, "smp icache")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP test refused: busy or display touched\r\n");
        else if (same(s, "smp icache"))
            smp_icache_test();
        else
            smp_test();
    } else if (same(s, "smp start")) {
        if (kernel_message_pending() || !rockusb_mmu_available() || app_display_touched())
            raw_text("SMP start refused: busy or display touched\r\n");
        else
            smp_start();
    } else if (same(s, "mmu test"))
        shell_mmu_test(0);
    else if (same(s, "cache test"))
        shell_mmu_test(1);
#if EMMC_WL_TUNED_VERIFY
    else if (same(s, "cache emmc"))
        shell_mmu_test(2);
#endif
    else if (same(s, "apps"))
        shell_apps();
    else if (same(s, "log info")) {
        loader_log_verbose = 0;
        raw_text("Log: info\r\n");
    } else if (same(s, "log debug")) {
        loader_log_verbose = 1;
        raw_text("Log: debug\r\n");
    } else if (same(s, "log status"))
        raw_text(loader_log_verbose ? "Log: debug\r\n" : "Log: info\r\n");
    else if (same(s, "status") || same(s, "emmc")) {
        msg(rockusb_configured() ? "USB: configured\n" : "USB: not configured\n");
        storage_summary();
        const struct rk3588_mmc_card *card = emmc_probe_card();
        if (storage_ready && card) {
            dec("Capacity: ", card->capacity_bytes / 1048576u, " MiB");
            emmc_log_summary();
        }
    } else if (same(s, "run app") || same(s, "run emmc") || same(s, "run mipi") ||
               same(s, "mipi")) {
        if (smp_experiment_active() || rockusb_busy()) {
            raw_text("app refused: SMP experiment or USB busy\r\n");
            return;
        }
        unsigned id = same(s, "run app") ? 0 : same(s, "run emmc") ? 2 : 1;
        if (!kernel_post_message(KERNEL_MSG_APP_RUN, KERNEL_SOURCE_SHELL, id))
            raw_text("kernel busy; retry\r\n");
    } else if (s[0] == 'e' && s[1] == 'c' && s[2] == 'h' && s[3] == 'o' && s[4] == ' ') {
        raw_text(s + 5);
        raw_text("\r\n");
    } else
        raw_text("unknown command; type help\r\n");
}
