extern void single_boot_try(void);

const char *boot_handoff(void) {
    single_boot_try();
    return "embedded loader handoff failed";
}
