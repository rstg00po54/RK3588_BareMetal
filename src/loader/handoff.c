extern void direct_usb_main(void);
extern void boot_message(const char *s);

/* Deliberately identical after MaskROM download and eMMC boot. */
const char *boot_handoff(void) {
    boot_message("ddr ready; waiting for host commands\n");
    direct_usb_main();
    return "loader command service failed";
}
