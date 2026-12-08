#ifndef ROCKUSB_CODEC_H
#define ROCKUSB_CODEC_H
#include <stdint.h>

/* USB Bulk-Only Transport 线格式；不依赖 MMIO、DMA 或存储驱动。
 * 本实验 Loader 只支持 LUN0；校验规则保持原 RockUSB 实现。 */
#define USB_BOT_CBW_BYTES 31u
#define USB_BOT_CSW_BYTES 13u
struct usb_bot_cbw {
    uint32_t tag;
    uint32_t transfer_bytes;
    uint8_t direction;
    uint8_t cdb_length;
    uint8_t opcode;
};
uint32_t usb_bot_get_le32(const volatile uint8_t *p);
void usb_bot_put_le32(volatile uint8_t *p, uint32_t value);
/* 成功返回1；失败返回0且不修改 out。DMA 完成屏障由调用者负责。 */
int usb_bot_decode_cbw(const volatile uint8_t *p, unsigned actual, struct usb_bot_cbw *out);
void usb_bot_encode_csw(volatile uint8_t *p, uint32_t tag, uint32_t residue, uint8_t status);

/* USB2 描述符与 SETUP 线格式，不依赖 MMIO/DMA。
 * DWC3 speed: 0=HS, 1=FS。other_speed 由 EP0 回复路径改类型为7。 */
struct usb_setup_packet {
    unsigned bm, request, value, index, length;
};
struct usb_descriptor_view {
    const uint8_t *data;
    unsigned size, other_speed;
};
void usb_setup_decode(const volatile uint8_t *p, struct usb_setup_packet *out);
int usb_descriptor_lookup(unsigned type, unsigned speed, struct usb_descriptor_view *out);
/* 字符串 0 查询语言表；字符串 1/2 支持英语（美国）0x0409。 */
int usb_string_descriptor_lookup(unsigned index, unsigned lang, struct usb_descriptor_view *out);
#endif
