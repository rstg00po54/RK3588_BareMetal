#ifndef RK3588_USB_DESCRIPTORS_H
#define RK3588_USB_DESCRIPTORS_H
#include <stdint.h>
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
#endif
