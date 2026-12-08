#ifndef SRAM_LOADER_SHELL_H
#define SRAM_LOADER_SHELL_H
/* At most one UART character per service iteration; never wait for RX. */
enum loader_shell_action {
    LS_NONE, LS_HELP, LS_INFO, LS_EMMC, LS_BOOT, LS_CANCEL, LS_VERSION, LS_LOG_INFO, LS_LOG_DEBUG, LS_LOG_STATUS, LS_UNKNOWN
};
void loader_shell_start(void);
enum loader_shell_action loader_shell_poll(void);
void loader_shell_prompt(void);
#endif
