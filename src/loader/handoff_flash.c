extern void flash_boot_try(void);
extern void direct_usb_main(void);
extern void boot_message(const char *s);

const char *boot_handoff(void) {
    flash_boot_try();
    boot_message("flash boot unavailable; USB rescue\n");
    boot_message("ddr ready; usb takeover\n");
    direct_usb_main();
    return "usb takeover failed";
}
