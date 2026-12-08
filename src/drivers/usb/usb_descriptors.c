#include "usb_descriptors.h"
#include "../../include/usb_identity.h"

static const unsigned char dev4[] = {18, 1, 1, 2, 0, 0, 0, 64,
                                     RK_USB_ID_BYTES(RK_USB_DEV_VID),
                                     RK_USB_ID_BYTES(RK_USB_OS_PID),
                                     1, 0x11, 1, 2, 0, 1};
/* USB 字符串使用 UTF-16LE；不提供序列号，保留 VID/PID 与协议版本。 */
static const unsigned char lang4[] = {4, 3, 0x09, 0x04};
static const unsigned char manufacturer4[] = {34,  3, 'R', 0, 'K', 0, '3', 0, '5', 0, '8', 0,
                                              '8', 0, ' ', 0, 'B', 0, 'a', 0, 'r', 0, 'e', 0,
                                              'M', 0, 'e', 0, 't', 0, 'a', 0, 'l', 0};
static const unsigned char product4[] = {20, 3, 'R', 0, 'K', 0, '3', 0, '5', 0,
                                         '8', 0, '8', 0, ' ', 0, 'O', 0, 'S', 0};
static const unsigned char cfg4[] = {9, 2, 32, 0, 1,    1, 0, 0x80, 50, 9, 4, 0,    0, 2, 0xff, 6,
                                     5, 0, 7,  5, 0x01, 2, 0, 2,    0,  7, 5, 0x81, 2, 0, 2,    0};
static const unsigned char cfgfs[] = {9,  2, 32, 0,    1, 1,    0, 0x80, 50, 9,    4,
                                      0,  0, 2,  0xff, 6, 5,    0, 7,    5,  0x01, 2,
                                      64, 0, 0,  7,    5, 0x81, 2, 64,   0,  0};
static const unsigned char qual4[] = {10, 6, 1, 2, 0, 0, 0, 64, 1, 0};
/* 保留历史 bcdUSB=0x0201；当前 OS 由独立 VID/PID 识别。
 * BOS 含 USB 2.0 Extension，不宣告尚未实现的 LPM 或 SuperSpeed。
 * 总长 12 字节；reply4 按 wLength 截断，兼容先读 5 字节头部。 */
static const unsigned char bos4[] = {5, 0x0f, 12, 0, 1, 7, 0x10, 2, 0, 0, 0, 0};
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
            data = dev4;
            size = sizeof(dev4);
            break;
        case 2:
            data = speed == 0 ? cfg4 : cfgfs;
            size = sizeof(cfg4);
            break;
        case 6:
            data = qual4;
            size = sizeof(qual4);
            break;
        case 7:
            data = speed == 0 ? cfgfs : cfg4;
            size = sizeof(cfg4);
            other = 1;
            break;
        case 0x0f:
            data = bos4;
            size = sizeof(bos4);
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
        data = lang4;
        size = sizeof(lang4);
    } else if (lang == 0x0409 && index == 1) {
        data = manufacturer4;
        size = sizeof(manufacturer4);
    } else if (lang == 0x0409 && index == 2) {
        data = product4;
        size = sizeof(product4);
    } else
        return 0;
    out->data = data;
    out->size = size;
    out->other_speed = 0;
    return 1;
}
