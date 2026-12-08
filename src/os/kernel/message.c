#include "message.h"

static struct kernel_message pending;
static unsigned occupied;

int kernel_post_message(enum kernel_message_type type, enum kernel_message_source source,
                        unsigned arg) {
    if (occupied || (unsigned)type > KERNEL_MSG_OS_UPDATE ||
        (unsigned)source > KERNEL_SOURCE_SHELL)
        return 0;
    pending = (struct kernel_message){type, source, arg};
    occupied = 1;
    return 1;
}
int kernel_take_message(struct kernel_message *out) {
    if (!occupied)
        return 0;
    *out = pending;
    occupied = 0;
    return 1;
}
int kernel_message_pending(void) { return occupied != 0; }
int kernel_message_pending_from(enum kernel_message_source source) {
    return occupied && pending.source == source;
}
