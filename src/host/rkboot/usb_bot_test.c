#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "usb_bot.h"

#define CHECK(expr)                                                                                \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            fprintf(stderr, "BOT check failed at line %d\n", __LINE__);                            \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main(void) {
    uint8_t cbw[USB_BOT_CBW_BYTES] = {0x55, 0x53, 0x42, 0x43, 0x78, 0x56, 0x34, 0x12,
                                      0x00, 0x00, 0x01, 0x00, 0x80, 0,    10,   0x14};
    struct usb_bot_cbw out = {0};
    CHECK(usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    CHECK(out.tag == 0x12345678u && out.transfer_bytes == 65536u);
    CHECK(out.direction == 0x80 && out.cdb_length == 10 && out.opcode == 0x14);
    CHECK(!usb_bot_decode_cbw(cbw, 30, &out));
    CHECK(!usb_bot_decode_cbw(cbw, 32, &out));
    cbw[0] = 0;
    CHECK(!usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    cbw[0] = 0x55;
    cbw[13] = 1;
    CHECK(!usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    cbw[13] = 0;
    cbw[14] = 0;
    CHECK(!usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    cbw[14] = 17;
    CHECK(!usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    cbw[14] = 16;
    cbw[12] = 0x81;
    CHECK(!usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    CHECK(out.tag == 0x12345678u && out.cdb_length == 10);
    cbw[12] = 0;
    cbw[15] = 0xdf;
    CHECK(usb_bot_decode_cbw(cbw, sizeof(cbw), &out));
    CHECK(out.direction == 0 && out.cdb_length == 16 && out.opcode == 0xdf);
    uint8_t csw[15];
    memset(csw, 0xa5, sizeof(csw));
    const uint8_t expected[] = {0x55, 0x53, 0x42, 0x53, 0x78, 0x56, 0x34, 0x12, 0, 0, 1, 0, 1};
    usb_bot_encode_csw(csw + 1, out.tag, out.transfer_bytes, 1);
    CHECK(!memcmp(csw + 1, expected, sizeof(expected)));
    CHECK(csw[0] == 0xa5 && csw[14] == 0xa5);
    usb_bot_encode_csw(csw + 1, out.tag, 0, 0);
    CHECK(usb_bot_get_le32(csw + 9) == 0 && csw[13] == 0);
    puts("USB BOT codec PASS");
    return 0;
}
