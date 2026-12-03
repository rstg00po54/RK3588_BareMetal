#ifndef DDR_APP_ABI_H
#define DDR_APP_ABI_H
#include <stdint.h>
#include <stddef.h>
#define DDR_APP_MAGIC 0x31504144u /* DAP1 */
#define DDR_APP_ABI 1u
#define DDR_APP_ENTRY 16u
#define DDR_APP_MAX 65536u
#define DDR_APP_NORMAL 0u
#define DDR_APP_MIPI 1u
#define DDR_APP_EMMC 2u
#define DDR_APP_COUNT 3u
/* ABI1 尾部可选扩展；旧应用仍可使用原有前缀。
 * 新应用必须检查 size 和函数指针。显存由 Loader 独占管理。 */
struct ddr_app_surface {
    uint32_t *pixels;
    uint32_t width, height, stride;
    size_t bytes;
};
struct ddr_app_api {
    uint32_t abi;
    uint32_t size;
    void (*puts)(const char *);
    uint64_t (*ticks)(void);
    int (*read_lba)(uint32_t, uint8_t *);
    int (*get_display)(struct ddr_app_surface *);
    int (*flush_display)(void);
};
#endif
