static uint32_t rd(unsigned off) {
    return loader_mmio_read32(USB + off);
}
static void wr(unsigned off, uint32_t v) {
    loader_mmio_write32(USB + off, v);
    barrier();
}
#define debug_val(...)                                                                             \
    do {                                                                                           \
        if (loader_log_verbose)                                                                    \
            val(__VA_ARGS__);                                                                      \
    } while (0)
#define debug_msg(s)                                                                               \
    do {                                                                                           \
        if (loader_log_verbose)                                                                    \
            msg(s);                                                                                \
    } while (0)
static int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if ((rd(off) & mask) == want)
            return 1;
        if (ticks() - t >= (uint64_t)ms * 24000)
            break;
    }
    val("timeout reg ", off);
    val("timeout val ", rd(off));
    return 0;
}
/* Shared GRF read helpers, used by snapshot and hardware module. */
#define USB2_GRF 0xfd5d0000ul
static uint32_t soc_read(uintptr_t a) {
    return *(volatile uint32_t *)a;
}
static void soc_mask(uintptr_t a, uint32_t mask, uint32_t value) {
    *(volatile uint32_t *)a = (mask << 16) | (value & mask);
    barrier();
}
/* Whitelist of documented/read-only configuration and status addresses.
 * Capture without UART output so enumeration timing is not changed by logs.
 * Entry is CODE472 entry, after CODE471 handoff, not raw BootROM state. */
static const uint32_t usb_reglist[] = {
    0xfd5ac01c, 0xfd5d0000, 0xfd5d0004, 0xfd5d0008, 0xfd5d000c, 0xfd5d0010, 0xfd5d00c0, 0xfd7c08a8,
    0xfd7c0928, 0xfd7c0aa8, 0xfd7c0b20, 0xfd7f0338, 0xfd7f0810, 0xfd7f0a10, 0xfc00c100, 0xfc00c104,
    0xfc00c110, 0xfc00c11c, 0xfc00c120, 0xfc00c12c, 0xfc00c130, 0xfc00c134, 0xfc00c164, 0xfc00c140,
    0xfc00c144, 0xfc00c148, 0xfc00c14c, 0xfc00c150, 0xfc00c200, 0xfc00c2c0, 0xfc00c300, 0xfc00c304,
    0xfc00c380, 0xfc00c400, 0xfc00c404, 0xfc00c408, 0xfc00c40c, 0xfc00c700, 0xfc00c704, 0xfc00c708,
    0xfc00c70c, 0xfc00c720, 0xfc00c80c, 0xfc00c81c};
#define USB_REG_N (sizeof(usb_reglist) / sizeof(usb_reglist[0]))
static uint32_t usb_reg_entry[USB_REG_N], usb_reg_armed[USB_REG_N];
static unsigned usb_entry_valid, usb_armed_valid;
static void usb_reg_capture(uint32_t *dst) {
    for (unsigned i = 0; i < USB_REG_N; ++i)
        dst[i] = soc_read(usb_reglist[i]);
}
static void usb_reg_compare(void) {
    msg(LOADER_USB_LEGACY ? "USB snapshot legacy takeover\n"
                          : "USB snapshot current initialization\n");
    if (!usb_entry_valid || !usb_armed_valid) {
        msg("USB snapshot incomplete\n");
        return;
    }
    msg("USBREG address / entry / armed / live (hex)\n");
    for (unsigned i = 0; i < USB_REG_N; ++i) {
        uint32_t v[4] = {usb_reglist[i], usb_reg_entry[i], usb_reg_armed[i],
                         soc_read(usb_reglist[i])};
        msg("USBREG ");
        for (unsigned j = 0; j < 4; ++j) {
            for (int b = 28; b >= 0; b -= 4)
                put("0123456789abcdef"[(v[j] >> b) & 15u]);
            if (j != 3)
                put(' ');
        }
        msg("\n");
    }
}
#if LOADER_USB_MST23
/* Experimental board policy: the same CODE472 works after MaskROM
 * with both MST23 registers = 0xffff0000; autonomous eMMC has
 * 0xffffffff. Match only that master's measured low half. Preserve
 * upper half, all other masters, region maps and enable controls.
 * Run with DWC3 stopped, before programming the DMA event ring.
 * Not a production secure-memory policy; master identity inferred
 * from the paired board snapshots, not yet verified by hardware test. */
static int usb_mst23_policy(void) {
    static const uintptr_t addr[] = {0xfe03009cu, 0xfe03809cu};
    uint32_t saved[2];
    if ((rd(DCTL) & RUN) || !(rd(DSTS) & HALT)) {
        msg("USB MST23 policy refused: controller not halted\n");
        return 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        saved[i] = soc_read(addr[i]);
        debug_val("USB MST23 before ", ((uint64_t)addr[i] << 32) | saved[i]);
        if ((saved[i] & 0xffff0000u) != 0xffff0000u ||
            ((saved[i] & 0xffffu) != 0xffffu && (saved[i] & 0xffffu) != 0)) {
            val("USB MST23 unexpected value ", ((uint64_t)addr[i] << 32) | saved[i]);
            msg("USB MST23 unexpected baseline; no write\n");
            return 0;
        }
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (saved[i] & 0xffffu)
            *(volatile uint32_t *)addr[i] = saved[i] & 0xffff0000u;
        barrier();
        uint32_t got = soc_read(addr[i]);
        debug_val("USB MST23 after ", ((uint64_t)addr[i] << 32) | got);
        if (got != (saved[i] & 0xffff0000u)) {
            val("USB MST23 failed readback ", ((uint64_t)addr[i] << 32) | got);
            for (unsigned j = 0; j <= i; ++j) {
                *(volatile uint32_t *)addr[j] = saved[j];
                barrier();
                val("USB MST23 rollback ", ((uint64_t)addr[j] << 32) | soc_read(addr[j]));
            }
            msg("USB MST23 readback failed\n");
            return 0;
        }
    }
    msg("USB MST23 policy PASS\n");
    return 1;
}
#endif

/* Read-only firewall snapshot, documented ranges from TF-A RK3588
 * drivers/secure/secure.h. Do not modify master permissions or regions.
 * Compare the exact same loader in MaskROM and autonomous eMMC boot. */
static void usb_dma_firewall(void) {
    static const struct {
        uint32_t base;
        unsigned regions, masters, controls;
    } fw[] = {{0xfe030000u, 16, 42, 1}, {0xfe038000u, 8, 43, 1}, {0xfe010000u, 16, 2, 4}};
    msg("USB DMA firewall read-only address/value\n");
    for (unsigned k = 0; k < sizeof(fw) / sizeof(fw[0]); ++k) {
        for (unsigned group = 0; group < 3; ++group) {
            unsigned n = group == 0 ? fw[k].regions : group == 1 ? fw[k].masters : fw[k].controls;
            unsigned off = group == 0 ? 0 : group == 1 ? 0x40 : 0xf0;
            for (unsigned i = 0; i < n; ++i) {
                uint32_t a = fw[k].base + off + i * 4;
                uint32_t v = soc_read(a);
                val("FW address/value ", ((uint64_t)a << 32) | v);
            }
        }
    }
    val("USB DMA bus error low ", rd(0xc130));
    val("USB DMA bus error high ", rd(0xc134));
}
static void snapshot(void) {
    val("dctl ", rd(DCTL));
    val("dsts ", rd(DSTS));
    val("gevntadrlo ", rd(0xc400));
    val("gevntadrhi ", rd(0xc404));
    val("gevntsiz ", rd(0xc408));
    val("gevntcount ", rd(CNT));
}
static int halt_device(void) {
    wr(DCTL, rd(DCTL) & ~(RUN | RESET | (1u << 19)));
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if (rd(DSTS) & HALT)
            return 1;
        unsigned n = rd(CNT) & 0xfffcu;
        if (n && n <= 256)
            wr(CNT, n);
        if (ticks() - t >= 12000000u)
            break;
    }
    return 0;
}
static int reset_device(void) {
    wr(DCTL, RESET);
    return wait(DCTL, RESET, 0, 500) && wait(DSTS, HALT, HALT, 500);
}

/* 保留寄存器读取动作，仅控制正常值的输出。失败值继续使用 val。 */
static void usb_hw_debug_value(const char *s, uint64_t v) {
    debug_val(s, v);
}
static const struct rk3588_usb2_io usb_hw_io = {.read = rd,
                                                .write = wr,
                                                .soc_read = soc_read,
                                                .soc_mask = soc_mask,
                                                .delay_ms = delay,
                                                .halt = halt_device,
                                                .device_reset = reset_device,
                                                .log = msg,
                                                .value = val,
                                                .debug_value = usb_hw_debug_value};
