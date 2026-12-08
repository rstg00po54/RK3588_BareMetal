#include <assert.h>
#include "message.h"

int main(void) {
    struct kernel_message m;
    assert(!kernel_message_pending());
    assert(!kernel_take_message(&m));
    assert(kernel_post_message(KERNEL_MSG_APP_RUN, KERNEL_SOURCE_USB, 2));
    assert(kernel_message_pending_from(KERNEL_SOURCE_USB));
    assert(!kernel_message_pending_from(KERNEL_SOURCE_SHELL));
    assert(!kernel_post_message(KERNEL_MSG_REBOOT, KERNEL_SOURCE_SHELL, 0));
    assert(kernel_take_message(&m));
    assert(m.type == KERNEL_MSG_APP_RUN && m.source == KERNEL_SOURCE_USB && m.arg == 2);
    assert(!kernel_take_message(&m));
    assert(kernel_post_message(KERNEL_MSG_REBOOT, KERNEL_SOURCE_SHELL, 0));
    assert(kernel_take_message(&m));
    assert(m.type == KERNEL_MSG_REBOOT && m.source == KERNEL_SOURCE_SHELL);
    assert(!kernel_post_message((enum kernel_message_type)99, KERNEL_SOURCE_USB, 0));
    assert(!kernel_post_message(KERNEL_MSG_REBOOT, (enum kernel_message_source)99, 0));
    assert(kernel_post_message(KERNEL_MSG_OS_UPDATE, KERNEL_SOURCE_USB, 0));
    assert(kernel_take_message(&m) && m.type == KERNEL_MSG_OS_UPDATE);
    assert(!kernel_message_pending());
    return 0;
}
