#include "dwc3_ep.h"

int dwc3_ep_command(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep, unsigned cmd,
                    uint32_t p0, uint32_t p1, uint32_t p2, uint32_t *result) {
    unsigned b = 0xc800u + ep * 16u;
    uint32_t phy = io->read(0xc200u);
    if (!legacy && (phy & ((1u << 6) | (1u << 8))))
        io->write(0xc200u, phy & ~((1u << 6) | (1u << 8)));
    if (!io->wait(b + 12, 1u << 10, 0, 50))
        return 0;
    io->write(b, p2);
    io->write(b + 4, p1);
    io->write(b + 8, p0);
    io->write(b + 12, cmd | (1u << 10));
    if (!io->wait(b + 12, 1u << 10, 0, 50))
        return 0;
    uint32_t got = io->read(b + 12);
    if (got & 0xf000u) {
        io->error("ep cmd error ", got);
        return 0;
    }
    *result = got;
    return 1;
}

/* 强制结束指定 transfer resource，不请求命令完成事件。
 * 调用方必须额外等待 DMA 收尾，之后才可释放或覆盖 TRB。 */
int dwc3_ep_end_transfer(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep,
                         unsigned resource) {
    if (ep < 2 || ep > 31 || !resource || resource > 127)
        return 0;
    uint32_t result;
    return dwc3_ep_command(io, legacy, ep, 8u | (1u << 11) | (resource << 16), 0, 0, 0, &result);
}

void dwc3_trb_prepare(volatile uint32_t *trb, uint64_t addr, unsigned len, unsigned type) {
    trb[0] = (uint32_t)addr;
    trb[1] = (uint32_t)(addr >> 32);
    trb[2] = len;
    trb[3] = (type << 4) | (1u << 11) | (1u << 10) | 3u;
}

/* Caller owns and validates the buffer and supplies the hardware barrier. */
int dwc3_ep_submit(const struct dwc3_ep_io *io, unsigned legacy, unsigned ep,
                   volatile uint32_t *trb, uint64_t addr, unsigned len, unsigned type,
                   void (*sync)(void), uint32_t *result) {
    uint64_t t = (uintptr_t)trb;
    dwc3_trb_prepare(trb, addr, len, type);
    sync();
    return dwc3_ep_command(io, legacy, ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0, result);
}
