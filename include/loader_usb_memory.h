#ifndef LOADER_USB_MEMORY_H
#define LOADER_USB_MEMORY_H
#ifndef LOADER_IRAM
#define LOADER_IRAM 0
#endif

/* CODE471 large SRAM: 0xff001000..0xff0c0fff.
 * CODE472 IRAM link: 0xff0c1000..0xff0d6fff, stack to 0xff0dd000.
 * Avoid last 64 KiB of System SRAM (0xff0f0000..0xff0fffff).
 * The ring has a 64-byte leading guard; preserve 256-byte alignment. */
#if LOADER_IRAM
#define USB_DMA_BASE 0xff0dd100UL
#define USB_LARGE_BUF 0xff0de400UL
#else
#define USB_DMA_BASE 0x02002000UL
#endif
#define USB_DMA_ADDR(offset) (USB_DMA_BASE + (offset))
#endif
