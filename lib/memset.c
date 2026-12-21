#include <stddef.h>

void *memset(void *dst, int c, size_t len) {
    unsigned char *p = (unsigned char *)dst;

    while (len != 0) {
        *p++ = (unsigned char)c;
        len--;
    }
    return dst;
}
