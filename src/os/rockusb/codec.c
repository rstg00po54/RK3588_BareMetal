#include "codec.h"
#include "../../include/usb_identity.h"

/* Bulk-only transport wire format. */
uint32_t usb_bot_get_le32(const volatile uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

void usb_bot_put_le32(volatile uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i)
        p[i] = (uint8_t)(value >> (8 * i));
}

int usb_bot_decode_cbw(const volatile uint8_t *p, unsigned actual, struct usb_bot_cbw *out) {
    if (actual != USB_BOT_CBW_BYTES || usb_bot_get_le32(p) != 0x43425355u || p[13] || !p[14] ||
        p[14] > 16 || (p[12] & 0x7fu))
        return 0;
    out->tag = usb_bot_get_le32(p + 4);
    out->transfer_bytes = usb_bot_get_le32(p + 8);
    out->direction = p[12];
    out->cdb_length = p[14];
    out->opcode = p[15];
    return 1;
}

void usb_bot_encode_csw(volatile uint8_t *p, uint32_t tag, uint32_t residue, uint8_t status) {
    usb_bot_put_le32(p, 0x53425355u);
    usb_bot_put_le32(p + 4, tag);
    usb_bot_put_le32(p + 8, residue);
    p[12] = status;
}

/* USB control requests and descriptors. */
static const unsigned char device_descriptor[] = {18, 1, 1, 2, 0, 0, 0, 64,
                                     RK_USB_ID_BYTES(RK_USB_DEV_VID),
                                     RK_USB_ID_BYTES(RK_USB_OS_PID),
                                     1, 0x11, 1, 2, 0, 1};
/* USB 字符串使用 UTF-16LE；不提供序列号，保留 VID/PID 与协议版本。 */
static const unsigned char language_descriptor[] = {4, 3, 0x09, 0x04};
static const unsigned char manufacturer_descriptor[] = {34,  3, 'R', 0, 'K', 0, '3', 0, '5', 0, '8', 0,
                                              '8', 0, ' ', 0, 'B', 0, 'a', 0, 'r', 0, 'e', 0,
                                              'M', 0, 'e', 0, 't', 0, 'a', 0, 'l', 0};
static const unsigned char product_descriptor[] = {20, 3, 'R', 0, 'K', 0, '3', 0, '5', 0,
                                         '8', 0, '8', 0, ' ', 0, 'O', 0, 'S', 0};
static const unsigned char hs_config_descriptor[] = {9, 2, 32, 0, 1,    1, 0, 0x80, 50, 9, 4, 0,    0, 2, 0xff, 6,
                                     5, 0, 7,  5, 0x01, 2, 0, 2,    0,  7, 5, 0x81, 2, 0, 2,    0};
static const unsigned char fs_config_descriptor[] = {9,  2, 32, 0,    1, 1,    0, 0x80, 50, 9,    4,
                                      0,  0, 2,  0xff, 6, 5,    0, 7,    5,  0x01, 2,
                                      64, 0, 0,  7,    5, 0x81, 2, 64,   0,  0};
static const unsigned char qualifier_descriptor[] = {10, 6, 1, 2, 0, 0, 0, 64, 1, 0};
/* 保留历史 bcdUSB=0x0201；当前 OS 由独立 VID/PID 识别。
 * BOS 含 USB 2.0 Extension，不宣告尚未实现的 LPM 或 SuperSpeed。
 * 总长 12 字节；ep0_send_data 按 wLength 截断，兼容先读 5 字节头部。 */
static const unsigned char bos_descriptor[] = {5, 0x0f, 12, 0, 1, 7, 0x10, 2, 0, 0, 0, 0};
void usb_setup_decode(const volatile uint8_t *p, struct usb_setup_packet *out) {
    out->bm = p[0];
    out->request = p[1];
    out->value = p[2] | (p[3] << 8);
    out->index = p[4] | (p[5] << 8);
    out->length = p[6] | (p[7] << 8);
}
int usb_descriptor_lookup(unsigned type, unsigned speed, struct usb_descriptor_view *out) {
    const uint8_t *data;
    unsigned size, other = 0;
    switch (type) {
        case 1:
            data = device_descriptor;
            size = sizeof(device_descriptor);
            break;
        case 2:
            data = speed == 0 ? hs_config_descriptor : fs_config_descriptor;
            size = sizeof(hs_config_descriptor);
            break;
        case 6:
            data = qualifier_descriptor;
            size = sizeof(qualifier_descriptor);
            break;
        case 7:
            data = speed == 0 ? fs_config_descriptor : hs_config_descriptor;
            size = sizeof(hs_config_descriptor);
            other = 1;
            break;
        case 0x0f:
            data = bos_descriptor;
            size = sizeof(bos_descriptor);
            break;
        default:
            return 0;
    }
    out->data = data;
    out->size = size;
    out->other_speed = other;
    return 1;
}

int usb_string_descriptor_lookup(unsigned index, unsigned lang, struct usb_descriptor_view *out) {
    const uint8_t *data;
    unsigned size;
    if (index == 0 && lang == 0) {
        data = language_descriptor;
        size = sizeof(language_descriptor);
    } else if (lang == 0x0409 && index == 1) {
        data = manufacturer_descriptor;
        size = sizeof(manufacturer_descriptor);
    } else if (lang == 0x0409 && index == 2) {
        data = product_descriptor;
        size = sizeof(product_descriptor);
    } else
        return 0;
    out->data = data;
    out->size = size;
    out->other_speed = 0;
    return 1;
}
