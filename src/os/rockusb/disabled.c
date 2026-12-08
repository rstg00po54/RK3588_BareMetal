#include "service.h"

/* No OS USB controller, protocol state or DMA buffers are used in this build.
 * The independent SRAM Loader can still upload or start this OS. */
int rockusb_capture_entry(void) { return 1; }
enum rockusb_result rockusb_start(void) { return ROCKUSB_OFFLINE; }
enum rockusb_result rockusb_poll(void) { return ROCKUSB_OK; }
int rockusb_active(void) { return 0; }
int rockusb_busy(void) { return 0; }
int rockusb_configured(void) { return 0; }
int rockusb_can_reboot(void) { return 1; }
int rockusb_storage_available(void) { return 1; }
int rockusb_mmu_available(void) { return 1; }
/* No USB-owned buffers exist. The eMMC driver's cache test checks its own guards. */
int rockusb_buffers_ok(void) { return 1; }
int rockusb_finish_app(void) { return 0; }
int rockusb_stop_for_reboot(void) { return 1; }
uintptr_t rockusb_prepare_update(void) { return 0; }
int rockusb_stop_after_fault(void) { return 1; }
int rockusb_shell_command(const char *s) { (void)s; return 0; }
