/* Included after RockUSB helpers. Cooperative EL3 apps; trusted lab code only. */
#include "ddr_app_abi.h"
#include "loader_memory_map.h"
#include "loader_mmu_layout.h"
#if DDR_APP_MAX + 2u * LM_GUARD_BYTES > LM_APP_STRIDE ||                                           \
    LM_APP_BASE + (DDR_APP_COUNT - 1u) * LM_APP_STRIDE + DDR_APP_MAX + LM_GUARD_BYTES >            \
        LM_APP_STACK_LO
#error "application slot overlap"
#endif
#define APP_BASE LM_APP_BASE
#define APP_STRIDE LM_APP_STRIDE
#define APP_STACK_LO LM_APP_STACK_LO
#define APP_STACK_TOP LM_APP_STACK_TOP

struct app_slot {
    unsigned size;
    uint32_t crc;
    unsigned runs;
    uint32_t result;
};
static struct app_slot apps[DDR_APP_COUNT];
static unsigned app_pending, app_mipi_used;
static unsigned shell_started, shell_len;
static char shell_line[80];

static uintptr_t app_base(unsigned id) {
    return APP_BASE + id * APP_STRIDE;
}
static const char *app_name(unsigned id) {
    return id == DDR_APP_NORMAL ? "app" : id == DDR_APP_MIPI ? "mipi" : "emmc";
}
static void raw_text(const char *s) {
    while (*s)
        put(*s++);
}
static void app_puts(const char *s) {
    raw_text("[app] ");
    while (*s) {
        if (*s == '\n')
            put('\r');
        put(*s++);
    }
}
static int app_read(uint32_t lba, uint8_t *data) {
    uintptr_t a = (uintptr_t)data;
    if (!storage_ready || a < APP_STACK_LO || a > APP_STACK_TOP - 512)
        return -1;
    int rc = emmc_probe_read_lba(lba, data);
    if (rc)
        storage_ready = 0;
    return rc;
}
#if LOADER_DISPLAY
#include "display_session.h"
/* 状态：0 冷态，1 扫描中，2 已关闭，3 错误，均不允许二次初始化。 */
static struct display_session resident_display;
static unsigned resident_display_state;
static int resident_display_on(void) {
    if (app_mipi_used || resident_display_state || !hot_cpu_ok())
        return -1;
    app_mipi_used = 1;
    struct fb_surface fb;
    if (display_init(&resident_display, app_puts) || display_get_surface(&resident_display, &fb))
        goto fail;
    for (size_t n = 0; n < fb.bytes / 4u; ++n)
        fb.pixels[n] = 0xff000000u;
    if (display_flush(&resident_display) || display_enable(&resident_display) ||
        display_monitor(&resident_display, 120))
        goto fail;
    resident_display_state = 1;
    msg("resident display active; framebuffer available\n");
    return 0;
fail:
    if (resident_display.started)
        (void)display_shutdown(&resident_display);
    resident_display_state = 3;
    msg("resident display failed; cold boot required\n");
    return -1;
}
static int resident_display_off(void) {
    if (resident_display_state != 1)
        return -1;
    int rc = display_shutdown(&resident_display);
    resident_display_state = rc ? 3 : 2;
    return rc;
}
static int app_display_surface(struct ddr_app_surface *out) {
    uintptr_t a = (uintptr_t)out;
    struct fb_surface fb;
    if (resident_display_state != 1 || !hot_cpu_ok() || a < APP_STACK_LO ||
        a > APP_STACK_TOP - sizeof(*out) || a % _Alignof(struct ddr_app_surface) ||
        display_get_surface(&resident_display, &fb))
        return -1;
    *out = (struct ddr_app_surface){fb.pixels, fb.width, fb.height, fb.stride, fb.bytes};
    return 0;
}
static int app_display_flush(void) {
    if (resident_display_state != 1 || !hot_cpu_ok())
        return -1;
    if (display_flush(&resident_display) || display_monitor(&resident_display, 1)) {
        (void)resident_display_off();
        resident_display_state = 3;
        return -1;
    }
    return 0;
}
#endif
static int reboot_prepare(void) {
    if (!hot_cpu_ok() || reboot_pending || hot_jump || app_pending || hot_state == 1)
        return -1;
#if LOADER_DISPLAY
    if (resident_display_state == 1 && resident_display_off()) {
        msg("reboot refused: display shutdown failed; power cycle required\n");
        return -1;
    }
    if (resident_display_state == 3)
        return -1;
#endif
    return 0;
}
static const struct ddr_app_api app_api = {.abi = DDR_APP_ABI,
                                           .size = sizeof(app_api),
                                           .puts = app_puts,
                                           .ticks = ticks,
                                           .read_lba = app_read,
#if LOADER_DISPLAY
                                           .get_display = app_display_surface,
                                           .flush_display = app_display_flush
#endif
};
extern uint32_t ddr_app_call(uintptr_t, const struct ddr_app_api *, uintptr_t);
__asm__(".pushsection .text.ddr_app_call,\"ax\",%progbits\n"
        ".global ddr_app_call\n"
        "ddr_app_call:\n"
        "stp x19,x30,[sp,#-16]!\n"
        "mov x19,sp\n"
        "mov sp,x2\n"
        "mov x9,x0\n"
        "mov x0,x1\n"
        "blr x9\n"
        "mov sp,x19\n"
        "ldp x19,x30,[sp],#16\n"
        "ret\n.popsection\n");

static uint32_t app_crc(uintptr_t a, unsigned size) {
    return loader_crc32((const volatile uint8_t *)a, size);
}
static int app_header(uintptr_t a, unsigned size, unsigned id) {
    const volatile uint32_t *h = (const volatile uint32_t *)a;
    return size >= 20 && size <= DDR_APP_MAX && !(size & 3) && h[0] == DDR_APP_MAGIC &&
           h[1] == DDR_APP_ABI && h[2] == DDR_APP_ENTRY && h[3] == id;
}
static int app_guard(uintptr_t base, unsigned size) {
    const volatile uint32_t *lo = (const volatile uint32_t *)(base - 64);
    const volatile uint32_t *hi = (const volatile uint32_t *)(base + size);
    for (unsigned i = 0; i < 16; ++i)
        if (lo[i] != MARK || hi[i] != MARK)
            return 0;
    return 1;
}
static void app_guard_init(uintptr_t base, unsigned size) {
    volatile uint32_t *lo = (volatile uint32_t *)(base - 64);
    volatile uint32_t *hi = (volatile uint32_t *)(base + size);
    for (unsigned i = 0; i < 16; ++i)
        lo[i] = hi[i] = MARK;
}
static int app_install(unsigned id) {
    if (id >= DDR_APP_COUNT || hot_state != 2 || hot_done != hot_size || !hot_cpu_ok() ||
        !hot_guards() || hot_checksum() != hot_crc || !app_header(HOT_BASE, hot_size, id))
        return 0;
    uintptr_t base = app_base(id);
    if (!app_guard(base, DDR_APP_MAX))
        return 0;
    apps[id].size = 0;
    volatile uint8_t *dst = (volatile uint8_t *)base;
    const volatile uint8_t *src = (const volatile uint8_t *)HOT_BASE;
    for (unsigned i = 0; i < hot_size; ++i)
        dst[i] = src[i];
    barrier();
    if (app_crc(base, hot_size) != hot_crc || !app_guard(base, DDR_APP_MAX))
        return 0;
    apps[id] = (struct app_slot){.size = hot_size, .crc = hot_crc};
    raw_text("\r\n[app] installed: ");
    raw_text(app_name(id));
    raw_text("\r\n");
    return 1;
}
static const char *app_run_error(unsigned id) {
    if (id >= DDR_APP_COUNT)
        return "unknown app";
    if (!apps[id].size)
        return "app not loaded; upload first";
    if (id == DDR_APP_MIPI && app_mipi_used)
        return "mipi already attempted; display cold-state recovery required";
    uintptr_t base = app_base(id);
    if (!hot_cpu_ok())
        return "cpu state invalid";
    if (!app_guard(base, DDR_APP_MAX))
        return "app slot guard failed";
    if (!app_guard(APP_STACK_LO, APP_STACK_TOP - APP_STACK_LO))
        return "app stack guard failed";
    if (!app_header(base, apps[id].size, id))
        return "app header invalid";
    if (app_crc(base, apps[id].size) != apps[id].crc)
        return "app crc mismatch";
    return 0;
}
static int app_can_run(unsigned id) {
    const char *error = app_run_error(id);
    if (!error)
        return 1;
    raw_text("\r\n[app] run refused: ");
    raw_text(error);
    raw_text("\r\n");
    return 0;
}
static void app_run(unsigned id) {
    if (!app_can_run(id))
        return;
#if EMMC_WL_TUNED_VERIFY
    emmc_write_policy_invalidate();
#endif
    if (id == DDR_APP_MIPI)
        app_mipi_used = 1;
    raw_text("\r\n========== app start: ");
    raw_text(app_name(id));
    raw_text(" ==========\r\n");
    __asm__ volatile("dsb sy; ic iallu; dsb sy; isb" ::: "memory");
    uint32_t rc = ddr_app_call(app_base(id) + DDR_APP_ENTRY, &app_api, APP_STACK_TOP);
    apps[id].result = rc;
    ++apps[id].runs;
    raw_text("\r\n========== app end: ");
    raw_text(app_name(id));
    raw_text(" ==========\r\n");
    val("app result ", rc);
    if (!app_guard(app_base(id), DDR_APP_MAX) ||
        !app_guard(APP_STACK_LO, APP_STACK_TOP - APP_STACK_LO) || !hot_cpu_ok()) {
        apps[id].size = 0;
        storage_ready = 0;
        msg("app guard or cpu state fail; power cycle required\n");
        return;
    }
    raw_text("[shell] returned to resident loader\r\n");
}
static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
static void shell_prompt(void) {
    raw_text("cc@rk3588:~$ ");
}
static void shell_apps(void) {
    for (unsigned id = 0; id < DDR_APP_COUNT; ++id) {
        raw_text(app_name(id));
        raw_text(apps[id].size ? ": loaded\r\n" : ": empty\r\n");
        if (apps[id].size) {
            val("app bytes ", apps[id].size);
            val("app runs ", apps[id].runs);
            val("app last result ", apps[id].result);
        }
    }
}
static int shell_usb_busy(void) {
    return usb_service && ((config_reported && S.bulk_phase != 1) || (rd(CNT) & 0xfffcu));
}
/* Read-only diagnostics: do not change system registers or cache state. */
static void shell_cpu_status(void) {
    uint64_t el, midr, mpidr, sctlr, ctr, mmfr, tcr, mair, ttbr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, midr_el1; mrs %2, mpidr_el1"
                     : "=r"(el), "=r"(midr), "=r"(mpidr));
    val("CurrentEL ", el >> 2);
    val("MIDR_EL1 ", midr);
    val("MPIDR_EL1 ", mpidr);
    if (el != 12) {
        raw_text("EL3 required for MMU status\r\n");
        return;
    }
    __asm__ volatile("mrs %0, sctlr_el3; mrs %1, ctr_el0; mrs %2, id_aa64mmfr0_el1"
                     : "=r"(sctlr), "=r"(ctr), "=r"(mmfr));
    __asm__ volatile("mrs %0, tcr_el3; mrs %1, mair_el3; mrs %2, ttbr0_el3"
                     : "=r"(tcr), "=r"(mair), "=r"(ttbr));
    val("SCTLR_EL3 ", sctlr);
    raw_text(sctlr & 1u ? "MMU: ON\r\n" : "MMU: OFF\r\n");
    raw_text(sctlr & 4u ? "DCache: ON\r\n" : "DCache: OFF\r\n");
    raw_text(sctlr & (1u << 12) ? "ICache: ON\r\n" : "ICache: OFF\r\n");
    val("CTR_EL0 ", ctr);
    dec("DCache min line: ", 4u << ((ctr >> 16) & 15u), " bytes");
    val("ID_AA64MMFR0_EL1 ", mmfr);
    val("TCR_EL3 ", tcr);
    val("MAIR_EL3 ", mair);
    val("TTBR0_EL3 ", ttbr);
}

/* Manual short MMU-only probe; production runtime still requires M=C=0. */
extern int loader_mmu_probe(uint64_t tables, uint64_t scratch, uint64_t result[10], uint64_t tcr,
                            uint64_t mair, unsigned mode);
static void shell_mmu_test(unsigned cache) {
    uint64_t sctlr, daif, mmfr, spsel;
    if (!hot_cpu_ok() || shell_usb_busy() || !storage_ready || hot_state || hot_jump ||
        app_pending || app_mipi_used || reboot_pending || usb_probe_pending || usb_probe_deadline ||
        usb_retry) {
        raw_text("MMU test refused: busy or incompatible state\r\n");
        return;
    }
    for (unsigned i = 0; i < DDR_APP_COUNT; ++i)
        if (apps[i].runs) {
            raw_text("MMU test refused: app has run; reboot first\r\n");
            return;
        }
    __asm__ volatile("mrs %0,sctlr_el3; mrs %1,daif; mrs %2,id_aa64mmfr0_el1; mrs %3,spsel"
                     : "=r"(sctlr), "=r"(daif), "=r"(mmfr), "=r"(spsel));
    if ((sctlr & ((1u << 25) | (1u << 19) | (1u << 12) | 5u)) || (daif & 0x3c0u) != 0x3c0u ||
        spsel != 1 || ((mmfr >> 28) & 15u) == 15u) {
        raw_text("MMU test refused: CPU preconditions\r\n");
        return;
    }
#if LOADER_COLD_RW_TEST && EMMC_WL_TUNED_VERIFY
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
    struct loader_mmu_tables *t = (struct loader_mmu_tables *)LM_MMU_TABLE_BASE;
    volatile uint64_t *scratch = (volatile uint64_t *)LM_MMU_TEST_BASE;
    const uint64_t pattern = 0x524b333538384d4dull;
    uint64_t result[10] = {0};
    if (cache) {
        uint64_t ctr;
        __asm__ volatile("mrs %0,ctr_el0" : "=r"(ctr));
        if (((ctr >> 16) & 15u) != 4u) {
            raw_text("Cache test refused: cache line is not 64 bytes\r\n");
            return;
        }
        scratch = (volatile uint64_t *)LM_CACHE_TEST_BASE;
        uint64_t elapsed[2] = {0};
        raw_text("Cache test: dedicated 4 KiB, 16 read passes\r\n");
        for (unsigned phase = 0; phase < 2; ++phase) {
            if (!(phase ? loader_mmu_build_cache(t, LM_MMU_TABLE_BASE)
                        : loader_mmu_build(t, LM_MMU_TABLE_BASE))) {
                raw_text("Cache table build FAIL\r\n");
                return;
            }
            for (unsigned n = 0; n < LM_CACHE_TEST_BYTES / 8u; ++n)
                scratch[n] = 1;
            for (unsigned n = 0; n < 10; ++n)
                result[n] = 0;
            barrier();
            int ok = loader_mmu_probe(LM_MMU_TABLE_BASE, LM_CACHE_TEST_BASE, result, LM_MMU_TCR,
                                      LM_MMU_MAIR, phase ? 1u : 2u);
            uint64_t after;
            __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
            val("Cache block descriptor ", t->low_l2[LM_CACHE_TEST_BASE >> 21]);
            val("Cache PAR before C ", result[0]);
            val(phase ? "Cache WB PAR active " : "Cache NC PAR active ", result[9]);
            val("Cache SCTLR active ", result[8]);
            val("Cache SCTLR restored ", after);
            elapsed[phase] = result[6];
            dec(phase ? "WB ticks: " : "NC ticks: ", elapsed[phase], "");
            dec("Cache sum: ", result[7], "");
            val("Cache first before write ", result[3]);
            val("Cache first after clean ", scratch[0]);
            if (!ok || after != sctlr || (result[0] & 1u) || (result[9] & 1u) ||
                (result[0] & 0x0000fffffffff000ull) != LM_CACHE_TEST_BASE ||
                (result[9] & 0x0000fffffffff000ull) != LM_CACHE_TEST_BASE ||
                (result[8] & 5u) != (phase ? 5u : 1u) ||
                (result[9] >> 56) != (phase ? 0xffu : 0x44u) ||
                (t->low_l2[LM_CACHE_TEST_BASE >> 21] & 0x1cu) != (phase ? 8u : 4u) ||
                !elapsed[phase] || result[7] != 8192u || result[3] != 1u || scratch[0] != ~1ull) {
                val("Cache ESR ", result[4]);
                val("Cache FAR ", result[5]);
                raw_text("Cache scoped test FAIL; reboot before retry\r\n");
                return;
            }
        }
        for (unsigned n = 0; n < LM_CACHE_TEST_BYTES / 8u; ++n)
            scratch[n] = 0;
        barrier();
        dec("NC time: ", elapsed[0] / 24u, " us");
        dec("WB time: ", elapsed[1] / 24u, " us");
        dec("Read speed ratio x100: ", elapsed[0] * 100u / elapsed[1], "");
        raw_text("Cache scoped test PASS; MMU/DCache OFF\r\n");
        return;
    }
    if (!loader_mmu_build(t, LM_MMU_TABLE_BASE)) {
        raw_text("MMU table build FAIL\r\n");
        return;
    }
    *scratch = pattern;
    barrier();
    raw_text("MMU test: scoped EL3 translation, DCache OFF\r\n");
    int ok =
        loader_mmu_probe(LM_MMU_TABLE_BASE, LM_MMU_TEST_BASE, result, LM_MMU_TCR, LM_MMU_MAIR, 0);
    uint64_t after;
    __asm__ volatile("mrs %0,sctlr_el3" : "=r"(after));
    val("MMU PAR DDR ", result[0]);
    val("MMU PAR UART ", result[1]);
    val("MMU PAR unmapped ", result[2]);
    val("MMU SCTLR restored ", after);
    if (!ok) {
        val("MMU ESR ", result[4]);
        val("MMU FAR ", result[5]);
    }
    const uint64_t pa_mask = 0x0000fffffffff000ull;
    if (ok && !(result[0] & 1u) && !(result[1] & 1u) && (result[2] & 1u) &&
        (result[0] & pa_mask) == LM_MMU_TEST_BASE && (result[1] & pa_mask) == 0xfeb50000ull &&
        result[3] == pattern && *scratch == ~pattern && after == sctlr)
        raw_text("MMU scoped test PASS; MMU/DCache OFF\r\n");
    else
        raw_text("MMU scoped test FAIL; use RESET if needed\r\n");
    *scratch = 0;
    barrier();
}

#if LOADER_DDR_RESIDENT
#include "fat32_shell.h"
#endif

static void shell_command(void) {
    const char *s = shell_line;
    if (!*s)
        return;
#if LOADER_DDR_RESIDENT
    if (fs_command(s))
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
#if LOADER_COLD_RW_TEST && EMMC_WL_TUNED_VERIFY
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
        shell_cpu_status();
    else if (same(s, "mmu test"))
        shell_mmu_test(0);
    else if (same(s, "cache test"))
        shell_mmu_test(1);
#if LOADER_COLD_RW_TEST && EMMC_WL_TUNED_VERIFY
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
            hot_state || hot_jump || app_pending || app_mipi_used || reboot_pending)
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
        app_run(id);
    } else if (s[0] == 'e' && s[1] == 'c' && s[2] == 'h' && s[3] == 'o' && s[4] == ' ') {
        raw_text(s + 5);
        raw_text("\r\n");
    } else
        raw_text("unknown command; type help\r\n");
}
static void shell_poll(void) {
    if (shell_usb_busy())
        return;
    if (!shell_started) {
        shell_started = 1;
        raw_text("\r\nrk3588 resident shell; type help\r\n");
        shell_prompt();
    }
    if (!(*(volatile uint32_t *)(UART + 0x14) & 1u))
        return;
    unsigned char ch = (unsigned char)*(volatile uint32_t *)UART;
    if (ch == 3 || ch == 12) {
        shell_len = 0;
        shell_line[0] = 0;
        raw_text(ch == 12 ? "\033[2J\033[H" : "^C\r\n");
        shell_prompt();
    } else if (ch == 8 || ch == 127) {
        if (shell_len) {
            --shell_len;
            raw_text("\b \b");
        }
    } else if (ch == '\r' || ch == '\n') {
        static unsigned last_cr;
        if (ch == '\n' && last_cr) {
            last_cr = 0;
            return;
        }
        last_cr = ch == '\r';
        raw_text("\r\n");
        shell_line[shell_len] = 0;
        shell_command();
        shell_len = 0;
        shell_line[0] = 0;
        shell_prompt();
    } else if (ch >= 32 && ch <= 126 && shell_len < sizeof(shell_line) - 1) {
        shell_line[shell_len++] = (char)ch;
        shell_line[shell_len] = 0;
        put((char)ch);
    }
}
