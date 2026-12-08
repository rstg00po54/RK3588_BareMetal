#ifndef OS_KERNEL_MESSAGE_H
#define OS_KERNEL_MESSAGE_H
enum kernel_message_type { KERNEL_MSG_REBOOT, KERNEL_MSG_APP_RUN, KERNEL_MSG_OS_UPDATE };
enum kernel_message_source { KERNEL_SOURCE_USB, KERNEL_SOURCE_SHELL };
struct kernel_message {
    enum kernel_message_type type;
    enum kernel_message_source source;
    unsigned arg;
};
/* Single-core mailbox: lifecycle operations are serialized, never overwritten.
 * A USB producer posts only after successful CSW completion. A future SMP
 * producer will need explicit synchronization; this is not a multi-core queue. */
int kernel_post_message(enum kernel_message_type type, enum kernel_message_source source,
                        unsigned arg);
int kernel_take_message(struct kernel_message *out);
int kernel_message_pending(void);
int kernel_message_pending_from(enum kernel_message_source source);
#endif
