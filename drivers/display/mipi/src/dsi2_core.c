#include "dsi2_core.h"
int dsi2_dcs_packet(unsigned vc, int lp, const uint8_t *data, size_t len, struct dsi2_packet *out)
{
    uint32_t type, fields;
    if (!out || !data || !len || len > 65535 || vc > 3)
        return -1;
    out->payload = 0;
    out->payload_len = 0;
    if (len == 1)
    {
        type = 0x05;
        fields = data[0];
    }
    else if (len == 2)
    {
        type = 0x15;
        fields = data[0] | ((uint32_t)data[1] << 8);
    }
    else
    {
        type = 0x39;
        fields = (uint32_t)len;
        out->payload = data;
        out->payload_len = len;
    }
    out->header = type | (vc << 6) | (fields << 8) | (lp ? DSI2_LP_CMD : 0);
    return 0;
}
uint32_t dsi2_payload_word(const uint8_t *data, size_t len)
{
    uint32_t v = 0;
    if (!data)
        return 0;
    for (size_t i = 0; i < len && i < 4; ++i)
        v |= (uint32_t)data[i] << (8 * i);
    return v;
}
int dsi2_clock_plan(unsigned port, unsigned parent, unsigned divisor, struct dsi2_cru_plan *out)
{
    uint32_t apb, gate;
    if (!out || port > 1 || parent > 3 || divisor < 1 || divisor > 128)
        return -1;
    apb = 1u << (4 + port);
    gate = apb | (1u << (6 + port));
    out->select_addr = RK3588_CRU_BASE + 0x300 + 4 * (114 + port);
    out->gate_addr = RK3588_CRU_BASE + 0x800 + 4 * 53;
    out->reset_addr = RK3588_CRU_BASE + 0xa00 + 4 * 53;
    out->select_write = (0x1ffu << 16) | (parent << 7) | (divisor - 1);
    out->gate_enable = gate << 16;
    out->apb_assert = (apb << 16) | apb;
    out->apb_deassert = apb << 16;
    return 0;
}
