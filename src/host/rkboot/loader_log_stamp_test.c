#include "loader_log_stamp.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static char buf[32];
static unsigned pos;
static void put(char c) {
    assert(pos + 1 < sizeof buf);
    buf[pos++] = c;
    buf[pos] = 0;
}
static void check(uint64_t ticks, const char *expected) {
    pos = 0;
    loader_log_stamp(put, ticks);
    assert(!strcmp(buf, expected));
}
int main(void) {
    check(0, "[0.000] ");
    check(23999, "[0.000] ");
    check(24000, "[0.001] ");
    check(23999999, "[0.999] ");
    check(24000000, "[1.000] ");
    check(24000000ULL * 123456 + 24000u * 7u, "[123456.007] ");
    puts("UART LOG STAMP PASS");
    return 0;
}
