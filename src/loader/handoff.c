extern void direct_usb_main(void);
extern void boot_message(const char *s);

/* Deliberately identical after MaskROM download and eMMC boot. */
const char *boot_handoff(void) {
    boot_message("Loader: starting USB\n");
    direct_usb_main();
    return "loader command service failed";
}
