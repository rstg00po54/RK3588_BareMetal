/* RK3588 OTG0 standalone USB2 peripheral initialization.
 * Reference: Rockchip U-Boot next-dev phy-rockchip-inno-usb2.c,
 * phy-rockchip-usbdp.c, dwc3-generic.c and dwc3/core.c;
 * Rockchip Linux develop-6.1 USB2 PHY and mainline clock/reset tables.
 * Independent implementation; no U-Boot runtime or USB3 PMA dependency.
 */
#include "rk3588_usb2_hw.h"

#define BIT(n) (1u << (n))
#define USB2_GRF       0xfd5d0000ul
#define USB_GRF_CON1   0xfd5ac01cul
#define USB_CLK_GATE   0xfd7c08a8ul
#define USB_TOP_GATE   0xfd7c0928ul
#define USB_OTG_RESET  0xfd7c0aa8ul
#define USB_GRF_RESET  0xfd7c0b20ul
#define USB_REF_GATE   0xfd7f0810ul
#define USB_PHY_RESET  0xfd7f0a10ul
#define GCTL          0xc110
#define GUCTL1        0xc11c
#define GSNPSID       0xc120
#define GUSB2PHYCFG   0xc200
#define GUSB3PIPECTL  0xc2c0
#define DCFG          0xc700
#define DCTL          0xc704
#define DEVTEN        0xc708
#define DSTS          0xc70c
#define DALEPENA      0xc720
#define RUN           BIT(31)
#define HALT          BIT(22)

static void detail(const struct rk3588_usb2_io *io, const char *s, uint64_t v)
{
    if (io->debug_value) io->debug_value(s, v);
    else io->value(s, v);
}

static int mask_check(const struct rk3588_usb2_io *io, uintptr_t a,
                      uint32_t mask, uint32_t value)
{
    io->soc_mask(a, mask, value);
    if ((io->soc_read(a) & mask) != (value & mask)) {
        io->value("USB HW readback address ", a);
        io->value("USB HW readback value ", io->soc_read(a));
        return 0;
    }
    return 1;
}

/* Enable only the OTG0 clocks and their ACLK parent, do not retune
 * shared PLLs or the USB2/HDPTX reference mux. */
static int usb_clocks(const struct rk3588_usb2_io *io)
{
    io->log("USB HW 1/5 clocks and APB reset\n");
    if (!mask_check(io, USB_TOP_GATE, BIT(0), 0) ||
        !mask_check(io, USB_CLK_GATE, 0x75u, 0) ||
        !mask_check(io, USB_REF_GATE, BIT(7), 0) ||
        !mask_check(io, USB_GRF_RESET, BIT(8), 0) ||
        !mask_check(io, USB_OTG_RESET, BIT(4), 0))
        return 0;
    io->delay_ms(2);
    return io->read(GSNPSID) == 0x5533300au;
}

/* Match the BSP PHY probe/power-on sequence, not the inherited SIDDQ
 * heuristic: reset the local PHY, tune, enable clock, leave suspend. */
static int usb_phy_init(const struct rk3588_usb2_io *io,
                        unsigned grf_phystatus)
{
    uint32_t con1 = 0x0188u | !!grf_phystatus;
    io->log("USB HW 2/5 USB2 PHY probe and power-on\n");
    if (!mask_check(io, USB_GRF_CON1, 0xffffu, con1) ||
        !mask_check(io, USB2_GRF + 8, BIT(13), 0))
        return 0;
    if (!mask_check(io, USB_PHY_RESET, BIT(7), BIT(7))) {
        io->soc_mask(USB_PHY_RESET, BIT(7), 0);
        return 0;
    }
    io->delay_ms(1);
    if (!mask_check(io, USB_PHY_RESET, BIT(7), 0))
        return 0;
    io->delay_ms(1);

    /* Rockchip USB2PHY0 tuning: suspend transceiver/termination,
     * HS voltage, pre-emphasis, and fixed peripheral IDDIG. */
    if (!mask_check(io, USB2_GRF + 0xc, 0x1fu, 0x15u) ||
        !mask_check(io, USB2_GRF + 4, 0xf00u, 0x900u) ||
        !mask_check(io, USB2_GRF + 8, 0x18u, 0x10u) ||
        !mask_check(io, USB2_GRF + 0x10, 3u, 3u) ||
        !mask_check(io, USB2_GRF, BIT(0), 0) ||
        !mask_check(io, USB2_GRF + 0xc, BIT(11), 0))
        return 0;
    io->delay_ms(2);
    if (!mask_check(io, USB_PHY_RESET, BIT(7), BIT(7))) {
        io->soc_mask(USB_PHY_RESET, BIT(7), 0);
        return 0;
    }
    io->delay_ms(1);
    if (!mask_check(io, USB_PHY_RESET, BIT(7), 0))
        return 0;
    io->delay_ms(3);
    detail(io, "USB HW PHY analog ", io->soc_read(USB2_GRF + 8));
    detail(io, "USB HW PHY suspend ", io->soc_read(USB2_GRF + 0xc));
    detail(io, "USB HW UTMI status ", io->soc_read(USB2_GRF + 0xc0));
    return 1;
}

static int usb_bus_reset(const struct rk3588_usb2_io *io)
{
    io->log("USB HW 3/5 OTG0 bus and DWC3 core reset\n");
    /* The caller has already stopped DMA. This is SRST_A_USB3OTG0,
     * not the USB2 analog reset or the DCTL device soft reset. */
    if (!mask_check(io, USB_OTG_RESET, BIT(4), BIT(4))) {
        io->soc_mask(USB_OTG_RESET, BIT(4), 0);
        return 0;
    }
    io->delay_ms(1);
    if (!mask_check(io, USB_OTG_RESET, BIT(4), 0))
        return 0;
    io->delay_ms(2);
    if (io->read(GSNPSID) != 0x5533300au ||
        !io->device_reset())
        return 0;

    /* Vendor U-Boot core reset with PHY interface reset asserted. */
    io->write(GCTL, io->read(GCTL) | BIT(11));
    io->write(GUSB3PIPECTL, io->read(GUSB3PIPECTL) | BIT(31));
    io->write(GUSB2PHYCFG, io->read(GUSB2PHYCFG) | BIT(31));
    io->delay_ms(100);
    io->write(GUSB3PIPECTL, io->read(GUSB3PIPECTL) & ~BIT(31));
    io->write(GUSB2PHYCFG, io->read(GUSB2PHYCFG) & ~BIT(31));
    io->delay_ms(100);
    io->write(GCTL, io->read(GCTL) & ~BIT(11));
    io->delay_ms(2);
    return !(io->read(GCTL) & BIT(11)) &&
           !(io->read(GUSB2PHYCFG) & BIT(31)) &&
           !(io->read(GUSB3PIPECTL) & BIT(31)) &&
           !(io->read(DCTL) & RUN) &&
           (io->read(DSTS) & HALT);
}

static int usb_core_config(const struct rk3588_usb2_io *io,
                           unsigned width, unsigned freeclk)
{
    io->log("USB HW 4/5 DWC3 clock, UTMI and peripheral mode\n");
    io->write(GUCTL1, io->read(GUCTL1) | BIT(26));
    /* Vendor U-Boot keeps USB3 SUSPHY off on Rockchip. USB2-only
     * routing is established by USB_GRF_CON1, not the USB3 PMA. */
    io->write(GUSB3PIPECTL, io->read(GUSB3PIPECTL) & ~BIT(17));
    uint32_t cfg = io->read(GUSB2PHYCFG) &
                   ~(BIT(3) | BIT(6) | BIT(8) | BIT(30) | BIT(31) |
                     (15u << 10));
    cfg |= width == 16 ? BIT(3) | (5u << 10) : 9u << 10;
    if (freeclk)
        cfg |= BIT(30);
    io->write(GUSB2PHYCFG, cfg);
    io->delay_ms(100);
    /* Device mode, normal scaledown, no core reset. Preserve other
     * hardware defaults and do not enable hibernation. */
    io->write(GCTL, (io->read(GCTL) &
                     ~((3u << 12) | BIT(11) | (3u << 4))) |
                    (2u << 12));
    io->delay_ms(100);
    detail(io, "USB HW GUCTL1 ", io->read(GUCTL1));
    detail(io, "USB HW GUSB2PHYCFG ", io->read(GUSB2PHYCFG));
    detail(io, "USB HW GUSB3PIPECTL ", io->read(GUSB3PIPECTL));
    return (io->read(GUCTL1) & BIT(26)) &&
           io->read(GUSB2PHYCFG) == cfg &&
           ((io->read(GCTL) >> 12) & 3u) == 2u;
}

/* Both fields are written by udphy_usb_bvalid_enable in U-Boot.
 * Do not force a session when raw PHY BVALID is absent. For USB
 * debugging with cable attached this selects the fixed device role.
 * Runtime role switching/detach handling belongs to a future layer. */
static int usb_peripheral_session(const struct rk3588_usb2_io *io)
{
    io->log("USB HW 5/5 BVALID routing and gadget handoff\n");
    /* Remove any earlier software override before sampling the PHY. */
    if (!mask_check(io, USB2_GRF + 0x10, BIT(3), 0) ||
        !mask_check(io, USB2_GRF + 8, 3u, 0u))
        return 0;
    io->delay_ms(2);
    uint32_t status = io->soc_read(USB2_GRF + 0xc0);
    detail(io, "USB HW raw UTMI ", status);
    if (status & BIT(6)) {
        if (!mask_check(io, USB2_GRF + 8, 3u, 3u) ||
            !mask_check(io, USB2_GRF + 0x10, 0xcu, 0xcu))
            return 0;
    } else {
        io->log("USB HW no BVALID; physical detection retained\n");
    }
    detail(io, "USB HW BVALID PHY ", io->soc_read(USB2_GRF + 8));
    detail(io, "USB HW BVALID GRF ", io->soc_read(USB2_GRF + 0x10));
    io->write(DEVTEN, 0);
    io->write(DALEPENA, 0);
    io->write(DCFG, io->read(DCFG) & ~((127u << 3) | 7u | BIT(22)));
    return !(io->read(DCTL) & RUN) && (io->read(DSTS) & HALT);
}

int rk3588_usb2_hw_init(const struct rk3588_usb2_io *io,
                       unsigned width, unsigned freeclk,
                       unsigned grf_phystatus)
{
    if (width != 8 && width != 16)
        return 0;
    if (!usb_clocks(io))
        return 0;
    if (!io->halt() && !io->device_reset())
        return 0;
    /* Disarm all inherited DMA before touching the PHY or reset lines. */
    io->write(DEVTEN, 0);
    io->write(DALEPENA, 0);
    io->write(0xc408, 0x80000000u);
    io->write(0xc400, 0);
    io->write(0xc404, 0);
    if (!usb_phy_init(io, grf_phystatus) ||
        !usb_bus_reset(io) ||
        !usb_core_config(io, width, freeclk) ||
        !usb_peripheral_session(io))
        return 0;
    io->log("USB HW init PASS\n");
    return 1;
}
