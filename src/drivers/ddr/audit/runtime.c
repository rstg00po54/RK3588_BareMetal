#include <stddef.h>
void *memset(void *p, int c, size_t n) {
    unsigned char *s = p;
    while (n--)
        *s++ = (unsigned char)c;
    return p;
}
