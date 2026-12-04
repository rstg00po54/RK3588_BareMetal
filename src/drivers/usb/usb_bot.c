#include "usb_bot.h"

uint32_t usb_bot_get_le32(const volatile uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void usb_bot_put_le32(volatile uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(value >> (8 * i));
}

int usb_bot_decode_cbw(const volatile uint8_t *p, unsigned actual,
                       struct usb_bot_cbw *out) {
    if (actual != USB_BOT_CBW_BYTES || usb_bot_get_le32(p) != 0x43425355u ||
        p[13] || !p[14] || p[14] > 16 || (p[12] & 0x7fu))
        return 0;
    out->tag = usb_bot_get_le32(p + 4);
    out->transfer_bytes = usb_bot_get_le32(p + 8);
    out->direction = p[12];
    out->cdb_length = p[14];
    out->opcode = p[15];
    return 1;
}

void usb_bot_encode_csw(volatile uint8_t *p, uint32_t tag,
                        uint32_t residue, uint8_t status) {
    usb_bot_put_le32(p, 0x53425355u);
    usb_bot_put_le32(p + 4, tag);
    usb_bot_put_le32(p + 8, residue);
    p[12] = status;
}
