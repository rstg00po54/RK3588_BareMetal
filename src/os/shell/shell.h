#ifndef OS_SHELL_H
#define OS_SHELL_H
/* UART input, line editing and synchronous command dispatch on the primary core. */
void shell_raw_text(const char *s);
void shell_prompt(void);
/* Drain hardware RX into the primary-core queue, never dispatch. */
void shell_capture_rx(void);
/* Returns 1 after dispatching a completed line; caller prints the prompt. */
int shell_poll(int busy, void (*dispatch)(const char *));
void shell_command(const char *s);
#endif
