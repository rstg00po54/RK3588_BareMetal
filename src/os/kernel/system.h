#ifndef OS_KERNEL_SYSTEM_H
#define OS_KERNEL_SYSTEM_H
extern unsigned storage_ready;
unsigned boot_image_limit(void);
void storage_init(void);
void storage_summary(void);
int kernel_reboot_prepare(void);
int kernel_usb_fault(void);
int kernel_dispatch(void);
#endif
