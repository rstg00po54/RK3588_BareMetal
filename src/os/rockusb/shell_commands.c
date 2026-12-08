#include "internal.h"

static int same(const char *a, const char *b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return *a == *b;
}
int rockusb_shell_command(const char *s) {
    if (same(s, "usb")) {
        if (usb_mmio_ok)
            usb_diag();
        else
            raw_text("USB registers unavailable\r\n");
    } else if (same(s, "usb probe")) {
        if (!usb_service || usb_probe_pending || usb_probe_deadline || rockusb_busy() ||
            hot_state || app_pending || reboot_pending)
            raw_text("USB probe unavailable/busy\r\n");
        else {
            usb_probe_pending = 1;
            raw_text("USB SOF probe requested (100 ms)\r\n");
        }
    } else if (same(s, "usb fw")) {
        if (!usb_mmio_ok || !hot_cpu_ok() || rockusb_busy())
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
    }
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
    else
        return 0;
    return 1;
}
