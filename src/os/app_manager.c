#include "app_manager.h"
#include "loader_memory_map.h"
#include "loader_emmc.h"
#include "loader_crc32.h"
#include "emmc_write_perf.h"
#include "rockusb/runtime.h"
#include "rockusb/log.h"

#if DDR_APP_MAX + 2u * LM_GUARD_BYTES > LM_APP_STRIDE ||                                           \
    LM_APP_BASE + (DDR_APP_COUNT - 1u) * LM_APP_STRIDE + DDR_APP_MAX + LM_GUARD_BYTES >            \
        LM_APP_STACK_LO
#error "application slot overlap"
#endif
#define APP_BASE LM_APP_BASE
#define APP_STRIDE LM_APP_STRIDE
#define APP_STACK_LO LM_APP_STACK_LO
#define APP_STACK_TOP LM_APP_STACK_TOP
#define MARK 0xa5a5a5a5u

static struct app_slot apps[DDR_APP_COUNT];
static unsigned app_mipi_used;
static unsigned *app_storage_ready;

static uintptr_t app_base(unsigned id) {
    return APP_BASE + id * APP_STRIDE;
}
const char *app_name(unsigned id) {
    return id == DDR_APP_NORMAL ? "app" : id == DDR_APP_MIPI ? "mipi" : "emmc";
}
static void raw_text(const char *s) {
    while (*s)
        rockusb_log_put(*s++);
}
static void app_puts(const char *s) {
    raw_text("[app] ");
    while (*s) {
        if (*s == '\n')
            rockusb_log_put('\r');
        rockusb_log_put(*s++);
    }
}
static int app_read(uint32_t lba, uint8_t *data) {
    uintptr_t a = (uintptr_t)data;
    if (!app_storage_ready || !*app_storage_ready || a < APP_STACK_LO || a > APP_STACK_TOP - 512)
        return -1;
    int rc = emmc_probe_read_lba(lba, data);
    if (rc)
        *app_storage_ready = 0;
    return rc;
}
#if LOADER_DISPLAY
#include "display_session.h"
/* 状态：0 冷态，1 扫描中，2 已关闭，3 错误，均不允许二次初始化。 */
static struct display_session resident_display;
static unsigned resident_display_state;
unsigned app_display_state(void) {
    return resident_display_state;
}
int resident_display_on(void) {
    if (app_mipi_used || resident_display_state || !app_cpu_ok())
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
    rockusb_log_msg("resident display active; framebuffer available\n");
    return 0;
fail:
    if (resident_display.started)
        (void)display_shutdown(&resident_display);
    resident_display_state = 3;
    rockusb_log_msg("resident display failed; cold boot required\n");
    return -1;
}
int resident_display_off(void) {
    if (resident_display_state != 1)
        return -1;
    int rc = display_shutdown(&resident_display);
    resident_display_state = rc ? 3 : 2;
    return rc;
}
static int app_display_surface(struct ddr_app_surface *out) {
    uintptr_t a = (uintptr_t)out;
    struct fb_surface fb;
    if (resident_display_state != 1 || !app_cpu_ok() || a < APP_STACK_LO ||
        a > APP_STACK_TOP - sizeof(*out) || a % _Alignof(struct ddr_app_surface) ||
        display_get_surface(&resident_display, &fb))
        return -1;
    *out = (struct ddr_app_surface){fb.pixels, fb.width, fb.height, fb.stride, fb.bytes};
    return 0;
}
static int app_display_flush(void) {
    if (resident_display_state != 1 || !app_cpu_ok())
        return -1;
    if (display_flush(&resident_display) || display_monitor(&resident_display, 1)) {
        (void)resident_display_off();
        resident_display_state = 3;
        return -1;
    }
    return 0;
}
#endif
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
int app_install_image(unsigned id, const volatile uint8_t *src, unsigned size, uint32_t crc) {
    if (id >= DDR_APP_COUNT || !app_cpu_ok() || !app_header((uintptr_t)src, size, id))
        return 0;
    uintptr_t base = app_base(id);
    if (!app_guard(base, DDR_APP_MAX))
        return 0;
    apps[id].size = 0;
    volatile uint8_t *dst = (volatile uint8_t *)base;
    for (unsigned i = 0; i < size; ++i)
        dst[i] = src[i];
    barrier();
    if (app_crc(base, size) != crc || !app_guard(base, DDR_APP_MAX))
        return 0;
    apps[id] = (struct app_slot){.size = size, .crc = crc};
    raw_text("\r\n[app] installed: ");
    raw_text(app_name(id));
    raw_text("\r\n");
    return 1;
}

uintptr_t app_load_begin(unsigned id) {
    if (id >= DDR_APP_COUNT)
        return 0;
    uintptr_t base = app_base(id);
    if (!app_guard(base, DDR_APP_MAX))
        return 0;
    apps[id].size = 0;
    return base;
}

int app_load_finish(unsigned id, unsigned size) {
    if (id >= DDR_APP_COUNT)
        return 0;
    uintptr_t base = app_base(id);
    if (!app_guard(base, DDR_APP_MAX) || !app_header(base, size, id))
        return 0;
    apps[id] = (struct app_slot){.size = size, .crc = app_crc(base, size)};
    return 1;
}

void app_init_guards(void) {
    for (unsigned id = 0; id < DDR_APP_COUNT; ++id)
        app_guard_init(app_base(id), DDR_APP_MAX);
    app_guard_init(APP_STACK_LO, APP_STACK_TOP - APP_STACK_LO);
}

const struct app_slot *app_get(unsigned id) {
    return id < DDR_APP_COUNT ? &apps[id] : 0;
}

unsigned app_display_touched(void) {
    return app_mipi_used;
}

static const char *app_run_error(unsigned id) {
    if (id >= DDR_APP_COUNT)
        return "unknown app";
    if (!apps[id].size)
        return "app not loaded; upload first";
    if (id == DDR_APP_MIPI && app_mipi_used)
        return "mipi already attempted; display cold-state recovery required";
    uintptr_t base = app_base(id);
    if (!app_cpu_ok())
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
int app_can_run(unsigned id) {
    const char *error = app_run_error(id);
    if (!error)
        return 1;
    raw_text("\r\n[app] run refused: ");
    raw_text(error);
    raw_text("\r\n");
    return 0;
}
void app_run(unsigned id, unsigned *storage_ready) {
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
    app_storage_ready = storage_ready;
    uint32_t rc = ddr_app_call(app_base(id) + DDR_APP_ENTRY, &app_api, APP_STACK_TOP);
    app_storage_ready = 0;
    apps[id].result = rc;
    ++apps[id].runs;
    raw_text("\r\n========== app end: ");
    raw_text(app_name(id));
    raw_text(" ==========\r\n");
    rockusb_log_val("app result ", rc);
    if (!app_guard(app_base(id), DDR_APP_MAX) ||
        !app_guard(APP_STACK_LO, APP_STACK_TOP - APP_STACK_LO) || !app_cpu_ok()) {
        apps[id].size = 0;
        *storage_ready = 0;
        rockusb_log_msg("app guard or cpu state fail; power cycle required\n");
        return;
    }
    raw_text("[shell] returned to resident loader\r\n");
}
