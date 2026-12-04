#include <stdio.h>
#include <string.h>
#include "usb_descriptors.h"
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "USB descriptor check failed at line %d\n", __LINE__);                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)
int main(void) {
    const uint8_t setup[8] = {0x80, 6, 0, 2, 0, 0, 0, 1};
    struct usb_setup_packet s;
    usb_setup_decode(setup, &s);
    CHECK(s.bm == 0x80 && s.request == 6 && s.value == 0x0200 && s.index == 0 && s.length == 256);
    const uint8_t dev[] = {18, 1, 1, 2, 0, 0, 0, 64, 7, 0x22, 0x0b, 0x35, 1, 0x11, 1, 2, 0, 1};
    const uint8_t hs[] = {9, 2, 32, 0, 1, 1, 0, 0x80, 50, 9, 4, 0,    0, 2, 0xff, 6,
                          5, 0, 7,  5, 1, 2, 0, 2,    0,  7, 5, 0x81, 2, 0, 2,    0};
    const uint8_t fs[] = {9, 2, 32, 0, 1, 1, 0,  0x80, 50, 9, 4, 0,    0, 2,  0xff, 6,
                          5, 0, 7,  5, 1, 2, 64, 0,    0,  7, 5, 0x81, 2, 64, 0,    0};
    const uint8_t qual[] = {10, 6, 1, 2, 0, 0, 0, 64, 1, 0};
    const uint8_t bos[] = {5, 0x0f, 12, 0, 1, 7, 0x10, 2, 0, 0, 0, 0};
    struct usb_descriptor_view v;
    CHECK(usb_descriptor_lookup(1, 0, &v) && v.size == sizeof(dev) &&
          !memcmp(v.data, dev, sizeof(dev)) && !v.other_speed);
    CHECK(usb_descriptor_lookup(2, 0, &v) && v.size == sizeof(hs) &&
          !memcmp(v.data, hs, sizeof(hs)) && !v.other_speed);
    CHECK(usb_descriptor_lookup(2, 1, &v) && v.size == sizeof(fs) &&
          !memcmp(v.data, fs, sizeof(fs)) && !v.other_speed);
    CHECK(usb_descriptor_lookup(7, 0, &v) && v.size == sizeof(fs) &&
          !memcmp(v.data, fs, sizeof(fs)) && v.other_speed);
    CHECK(usb_descriptor_lookup(7, 1, &v) && v.size == sizeof(hs) &&
          !memcmp(v.data, hs, sizeof(hs)) && v.other_speed);
    CHECK(usb_descriptor_lookup(6, 0, &v) && v.size == sizeof(qual) &&
          !memcmp(v.data, qual, sizeof(qual)) && !v.other_speed);
    CHECK(usb_descriptor_lookup(15, 0, &v) && v.size == sizeof(bos) &&
          !memcmp(v.data, bos, sizeof(bos)) && !v.other_speed);
    CHECK(!usb_descriptor_lookup(3, 0, &v));
    const uint8_t lang[] = {4, 3, 9, 4};
    CHECK(usb_string_descriptor_lookup(0, 0, &v) && v.size == sizeof(lang) &&
          !memcmp(v.data, lang, sizeof(lang)) && !v.other_speed);
    const char *names[] = {"RK3588 BareMetal", "Resident Loader"};
    for (unsigned i = 0; i < 2; ++i) {
        unsigned n = (unsigned)strlen(names[i]);
        CHECK(usb_string_descriptor_lookup(i + 1, 0x0409, &v) && v.size == 2 + 2 * n &&
              v.data[0] == v.size && v.data[1] == 3 && !v.other_speed);
        for (unsigned j = 0; j < n; ++j)
            CHECK(v.data[2 + 2 * j] == (uint8_t)names[i][j] && v.data[3 + 2 * j] == 0);
    }
    CHECK(!usb_string_descriptor_lookup(0, 0x0409, &v));
    CHECK(!usb_string_descriptor_lookup(1, 0, &v));
    CHECK(!usb_string_descriptor_lookup(2, 0x0804, &v));
    CHECK(!usb_string_descriptor_lookup(3, 0x0409, &v));
    CHECK(!usb_string_descriptor_lookup(0xee, 0x0409, &v));
    puts("USB descriptors PASS");
    return 0;
}
