#ifndef RK3588_DWC3_EP_H
#define RK3588_DWC3_EP_H
#include <stdint.h>

/* 控制器端点命令，不依赖 RockUSB、BOT 或存储。
 * write 回调负责寄存器写后的 DSB，wait 保留调用方超时诊断。 */
struct dwc3_ep_io {
    uint32_t (*read)(unsigned off);
    void (*write)(unsigned off, uint32_t value);
    int (*wait)(unsigned off, uint32_t mask, uint32_t want, unsigned ms);
    void (*error)(const char *, uint64_t);
};
int dwc3_ep_command(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep, unsigned cmd,
                    uint32_t p0, uint32_t p1, uint32_t p2, uint32_t *result);
/* ENDTRANSFER ForceRM，无 IOC；调用方负责至少 1 ms DMA 收尾等待。 */
int dwc3_ep_end_transfer(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep,
                         unsigned resource);
/* 填写单个16字节 TRB，最后写 HWO；调用方必须在 STARTTRANSFER 前执行 DSB。 */
void dwc3_trb_prepare(volatile uint32_t *trb, uint64_t addr, unsigned len, unsigned type);
/* Prepare a TRB, synchronize DMA visibility, then issue STARTTRANSFER. */
int dwc3_ep_submit(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep,
                   volatile uint32_t *trb, uint64_t addr, unsigned len, unsigned type,
                   void (*sync)(void), uint32_t *result);
#endif
