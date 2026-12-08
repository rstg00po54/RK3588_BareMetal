#ifndef RK3588_USB_IDENTITY_H
#define RK3588_USB_IDENTITY_H
/* 1209:000e/000f are shared pid.codes private-test IDs, not unique
 * product allocations. Do not use on redistributed or production devices.
 * https://pid.codes/1209/000E/ and https://pid.codes/1209/000F/ */
#define RK_USB_ROM_VID    0x2207
#define RK_USB_ROM_PID    0x350b
#define RK_USB_DEV_VID    0x1209
#define RK_USB_LOADER_PID 0x000e
#define RK_USB_OS_PID     0x000f
#define RK_USB_ROM_ID     "2207:350b"
#define RK_USB_LOADER_ID  "1209:000e"
#define RK_USB_OS_ID      "1209:000f"
#define RK_USB_ID_BYTES(x) ((x) & 0xff), (((x) >> 8) & 0xff)
#endif
