#ifndef HIGH_TRAIN_H
#define HIGH_TRAIN_H
#include <stdint.h>
typedef struct
{
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
    void *ctx;
} high_io;
/* PHY-relative IO. Return -2 on added poll timeout; vendor polls indefinitely. */
int high_train_1e48(const high_io *, uint32_t freq, uint32_t rank, uint32_t phase,
                    uint32_t max_poll);
#endif
