#ifndef ROCKUSB_SERVICE_H
#define ROCKUSB_SERVICE_H
#include <stdint.h>

/* Public service boundary. No register or protocol state exposed. */
enum rockusb_result { ROCKUSB_OK, ROCKUSB_OFFLINE, ROCKUSB_FAULT };
int rockusb_capture_entry(void);
enum rockusb_result rockusb_start(void);
enum rockusb_result rockusb_poll(void);
int rockusb_active(void);
int rockusb_busy(void);
int rockusb_configured(void);
int rockusb_can_reboot(void);
int rockusb_storage_available(void);
int rockusb_mmu_available(void);
int rockusb_buffers_ok(void);
int rockusb_finish_app(void);
int rockusb_stop_for_reboot(void);
uintptr_t rockusb_prepare_update(void);
int rockusb_stop_after_fault(void);
int rockusb_shell_command(const char *s);
#endif
