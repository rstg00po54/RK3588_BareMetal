#include "internal.h"
#include "usb_identity.h"

#if EMMC_WL_SECTORS
uint32_t wl_lba;
unsigned wl_count;
uint64_t wl_begin, wl_payload_done, wl_storage_done;
unsigned wl_perf_bytes, wl_perf_pending;
struct rockusb_write_stats write_perf;
#endif
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
unsigned write_staged, write_offset;
#endif
unsigned hot_state, hot_size, hot_done, hot_jump;
unsigned reboot_pending, app_pending;
unsigned usb_service, usb_mmio_ok;
unsigned usb_retry, usb_phy_width = 16, usb_freeclk = 0, usb_grf_phystatus;
unsigned usb_events, usb_device_events;
unsigned usb_sof_events, usb_probe_pending;
unsigned usb_probe_frames, usb_probe_count, usb_probe_sof, usb_probe_saved_mask;
uint64_t usb_probe_deadline;
uint32_t ep0_start_cmd[2];
unsigned ep0_modify_count;
unsigned bulk_out_resource, usb_recoveries;
uint32_t usb_trace[16];
uint32_t hot_crc;

int hot_guards(void) {
    for (unsigned i = 0; i < 16; ++i)
        if (HOT_PRE[i] != MARK || HOT_POST[i] != MARK)
            return 0;
    return 1;
}
int hot_cpu_ok(void) {
    return app_cpu_ok();
}
uint32_t hot_checksum(void) {
    return loader_crc32((const volatile uint8_t *)HOT_BASE, hot_size);
}

int rock_csw(void) {
    volatile unsigned char *p = rock_in();
    usb_bot_encode_csw(p, S.tag, S.residue, (uint8_t)S.csw_status);
    S.bulk_phase = 3;
    S.in_len = USB_BOT_CSW_BYTES;
    return bulk_xfer(3, USB_BOT_CSW_BYTES);
}
int rock_data(unsigned len) {
    S.residue = 0;
    S.csw_status = 0;
    S.bulk_phase = 2;
    S.in_len = len;
    return bulk_xfer(3, len);
}
int app_install(unsigned id) {
    if (id >= DDR_APP_COUNT || hot_state != 2 || hot_done != hot_size || !hot_cpu_ok() ||
        !hot_guards() || hot_checksum() != hot_crc)
        return 0;
    return app_install_image(id, (const volatile uint8_t *)HOT_BASE, hot_size, hot_crc);
}

int rockusb_busy(void) {
    return usb_service && ((config_reported && S.bulk_phase != 1) ||
                           (rk3588_dwc3_read(CNT) & 0xfffcu));
}
int rockusb_active(void) { return usb_service != 0; }
int rockusb_configured(void) { return config4 != 0 && usb_service; }
int rockusb_can_reboot(void) {
    return !reboot_pending && !hot_jump && !app_pending && hot_state != 1;
}
int rockusb_storage_available(void) {
    return !rockusb_busy() && hot_state != 1 && !hot_jump && !app_pending &&
           !reboot_pending && !usb_probe_pending && !usb_probe_deadline;
}
int rockusb_mmu_available(void) {
    return rockusb_storage_available() && !hot_state && !usb_retry;
}
int rockusb_buffers_ok(void) { return read_guards() && hot_guards(); }

int rockusb_capture_entry(void) {
    debug_val("gsnpsid ", rk3588_dwc3_read(0xc120));
    if (rk3588_dwc3_read(0xc120) == 0x5533300au) {
        usb_reg_capture(usb_reg_entry);
        usb_entry_valid = 1;
    }
    if (LOADER_USB_LEGACY && usb_entry_valid) {
        msg("USB legacy takeover reference\n");
        if (rk3588_dwc3_halt())
            delay(300);
        if (!reset_device()) {
            msg("legacy reset failed\n");
            return 0;
        }
    }
    return 1;
}

enum rockusb_result rockusb_start(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    usb_service = 0;
    usb_events = usb_device_events = usb_sof_events = 0;
    usb_probe_pending = 0;
    usb_probe_deadline = 0;
    ep0_start_cmd[0] = ep0_start_cmd[1] = 0;
    ep0_modify_count = 0;
    bulk_out_resource = usb_recoveries = 0;
    S.config = S.reported = S.bulk_phase = 0;
    if (rk3588_dwc3_read(0xc120) != 0x5533300au) {
        msg("usb id guard fail; UART only\n");
        return ROCKUSB_OFFLINE;
    }
    usb_mmio_ok = 1;
    if (LOADER_USB_LEGACY) {
        /* Preserve the verified MaskROM takeover path. */
        delay(300);
        rk3588_dwc3_write(0xc110, (rk3588_dwc3_read(0xc110) & ~((3u << 12) | (1u << 11))) | (2u << 12));
        rk3588_dwc3_write(0xc200, rk3588_dwc3_read(0xc200) & ~((1u << 6) | (1u << 31)));
        usb_phy_width = (rk3588_dwc3_read(0xc200) & (1u << 3)) ? 16u : 8u;
        usb_freeclk = !!(rk3588_dwc3_read(0xc200) & (1u << 30));
        delay(2);
        rk3588_dwc3_write(0xc700, rk3588_dwc3_read(0xc700) & ~((127u << 3) | 7u | (1u << 22)));
        rk3588_dwc3_write(0xc720, 0);
    } else if (!rk3588_usb2_hw_init(&usb_hw_io, usb_phy_width, usb_freeclk, usb_grf_phystatus)) {
        msg("USB HW init failed\n");
        return ROCKUSB_FAULT;
    }
#if LOADER_USB_MST23
    if (!usb_mst23_policy())
        return ROCKUSB_FAULT;
#endif
    debug_val("USB2 UTMI width ", usb_phy_width);
    usb_hw_debug_value("GUSB2PHYCFG awake ", rk3588_dwc3_read(0xc200));
    unsigned pending = rk3588_dwc3_read(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("old count invalid\n");
        return ROCKUSB_FAULT;
    }
    if (pending)
        rk3588_dwc3_write(CNT, pending);
    if (rk3588_dwc3_read(CNT) & 0xfffcu) {
        msg("old count not zero\n");
        return ROCKUSB_FAULT;
    }
    for (int i = -16; i < 80; ++i)
        ring[i] = MARK;
    barrier();
    for (int i = -16; i < 80; ++i) {
        if (ring[i] != MARK) {
            msg("USB ring CPU test fail\n");
            return ROCKUSB_FAULT;
        }
    }
    debug_msg("USB ring CPU test PASS\n");
    rk3588_dwc3_write(0xc400, RING);
    rk3588_dwc3_write(0xc404, 0);
    rk3588_dwc3_write(0xc408, 0x80000100u);
    /* Vendor gadget event mask (no SOF/EOPF flood); legacy stays unchanged. */
    rk3588_dwc3_write(0xc708, LOADER_USB_LEGACY ? 7u : 0x1e1fu);
    if (rk3588_dwc3_read(0xc400) != RING || rk3588_dwc3_read(0xc404) || (rk3588_dwc3_read(0xc408) & 0xffffu) != 256u) {
        msg("ring reg readback fail\n");
        return ROCKUSB_FAULT;
    }
    debug_msg("USB ring register test pass\n");
    /* 在控制器仍停止时初始化 DMA 工作区。 */
    for (unsigned i = 0; i < 0xf00 / 4; ++i)
        ((volatile uint32_t *)USB_DMA_ADDR(0x200u))[i] = 0;
    for (unsigned j = 0; j < 16; ++j) {
        ((volatile uint32_t *)USB_DMA_ADDR(0x7c0u))[j] = MARK;
        ((volatile uint32_t *)USB_DMA_ADDR(0xa00u))[j] = MARK;
        ((volatile uint32_t *)USB_DMA_ADDR(0xbc0u))[j] = MARK;
        ((volatile uint32_t *)USB_DMA_ADDR(0xe00u))[j] = MARK;
    }
    for (unsigned j = 0; j < 16; ++j) {
        READ_PRE[j] = MARK;
        READ_POST[j] = MARK;
#if LOADER_USB_DMA_IRAM
        ((volatile uint32_t *)(USB_LARGE_BUF - 64))[j] = MARK;
        ((volatile uint32_t *)(USB_LARGE_BUF + READ_MAX_SECTORS * 512u))[j] = MARK;
#endif
        HOT_PRE[j] = MARK;
        HOT_POST[j] = MARK;
    }
    barrier();
    if (!read_guards() || !hot_guards())
        return ROCKUSB_FAULT;
    debug_msg("read buffer guard pass\n");
    debug_msg("hot slot 0x05000000; 64 kib\n");
    if (!cmd4(0, 9, 0, 0, 0))
        return ROCKUSB_FAULT;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!cmd4(ep, 1, 64 << 3, (ep << 25) | (1 << 8) | (1 << 10), 0) || !cmd4(ep, 2, 1, 0, 0))
            return ROCKUSB_FAULT;
    }
    for (unsigned ep = 2; ep <= 3; ++ep)
        if (!cmd4(ep, 2, 1, 0, 0))
            return ROCKUSB_FAULT;
    rk3588_dwc3_write(0xc720, 3);
    if (!arm4())
        return ROCKUSB_FAULT;
    debug_val("EP0 initial setup start result ", ep0_start_cmd[0]);
    usb_hw_debug_value("USB TXFIFO0 ", rk3588_dwc3_read(0xc300));
    usb_hw_debug_value("USB RXFIFO0 ", rk3588_dwc3_read(0xc380));
    debug_msg("USB EP0 TRB armed\n");
    usb_reg_capture(usb_reg_armed);
    usb_armed_valid = 1;
    rk3588_dwc3_write(DCTL, rk3588_dwc3_read(DCTL) | RUN);
    if (!LOADER_USB_LEGACY && !wait(DSTS, HALT, 0, 500))
        return ROCKUSB_FAULT;
    usb_service = 1;
    msg("USB: waiting for host (" RK_USB_OS_ID ")\n");
    return ROCKUSB_OK;
}

static void cancel_probe(void) {
    if (usb_probe_deadline) {
        rk3588_dwc3_write(0xc708, usb_probe_saved_mask);
        usb_probe_deadline = 0;
    }
}

static void clear_dma_registers(void) {
    rk3588_dwc3_write(0xc720, 0);
    rk3588_dwc3_write(0xc408, 0x80000000u);
    rk3588_dwc3_write(0xc400, 0);
    rk3588_dwc3_write(0xc404, 0);
}

static enum rockusb_result retry_service(void) {
    cancel_probe();
    if (usb_service) {
        if (!rk3588_dwc3_halt() && !reset_device()) {
            usb_retry = 0;
            return ROCKUSB_FAULT;
        }
        clear_dma_registers();
    }
    unsigned was_active = usb_service;
    usb_phy_width = usb_retry & 255u;
    usb_freeclk = !!(usb_retry & 256u);
    usb_grf_phystatus = !!(usb_retry & 512u);
    usb_retry = 0;
    if (was_active)
        delay(300);
    return rockusb_start();
}

enum rockusb_result rockusb_poll(void) {
    if (usb_retry)
        return retry_service();
    if (!usb_service)
        return ROCKUSB_OK;
    /* The CSW handler posts a kernel message before yielding the service. */
    if (!poll_ep())
        return kernel_message_pending_from(KERNEL_SOURCE_USB) ? ROCKUSB_OK : ROCKUSB_FAULT;
    /* Short optional SOF event test. The normal event consumer
     * remains in charge of all DMA and EP0 traffic. */
    if (usb_probe_deadline && ticks() >= usb_probe_deadline) {
        rk3588_dwc3_write(0xc708, usb_probe_saved_mask);
        usb_probe_deadline = 0;
        val("USB probe SOF delta ", usb_sof_events - usb_probe_sof);
        val("USB probe all events delta ", usb_events - usb_probe_count);
        val("USB probe frame before ", usb_probe_frames);
        val("USB probe frame after ", (rk3588_dwc3_read(DSTS) >> 3) & 0x3fffu);
        val("USB probe bus error low ", rk3588_dwc3_read(0xc130));
        val("USB probe bus error high ", rk3588_dwc3_read(0xc134));
    }
    if (usb_probe_pending) {
        usb_probe_pending = 0;
        usb_probe_frames = (rk3588_dwc3_read(DSTS) >> 3) & 0x3fffu;
        usb_probe_count = usb_events;
        usb_probe_sof = usb_sof_events;
        usb_probe_saved_mask = rk3588_dwc3_read(0xc708);
        rk3588_dwc3_write(0xc708, usb_probe_saved_mask | (1u << 7));
        val("USB probe DEVTEN ", rk3588_dwc3_read(0xc708));
        usb_probe_deadline = ticks() + 2400000u;
    }
    return ROCKUSB_OK;
}

int rockusb_finish_app(void) {
    if (!usb_service || S.bulk_phase != 5 || !hot_cpu_ok())
        return 0;
    S.bulk_phase = 1;
    return bulk_xfer(2, BULK_LEN);
}

int rockusb_stop_for_reboot(void) {
    if (!usb_service)
        return 1;
    reboot_pending = 0;
    cancel_probe();
    delay(50);
    if (!rk3588_dwc3_halt()) {
        msg("reboot: USB halt not confirmed; refusing reset\n");
        return 0;
    }
    return 1;
}

/* Only the kernel may jump to the new image. The service validates its
 * staged bytes and releases all USB DMA ownership before handing it over. */
uintptr_t rockusb_prepare_update(void) {
    cancel_probe();
    if (hot_jump != 2 || hot_state != 2 || !hot_cpu_ok() || !hot_guards() ||
        hot_checksum() != hot_crc)
        return 0;
    debug_msg("hot run: stopping usb\n");
    delay(50);
    if (!rk3588_dwc3_halt() || !reset_device()) {
        msg("hot run halt failed; no jump\n");
        return 0;
    }
    clear_dma_registers();
    delay(300);
    usb_service = 0;
    debug_msg("hot run: usb halted; jumping\n");
    debug_val("hot entry ", HOT_BASE);
    return HOT_BASE;
}

/* A protocol/controller fault is not a kernel fault if DMA can be stopped. */
int rockusb_stop_after_fault(void) {
    cancel_probe();
    if (!rk3588_dwc3_halt() && !reset_device()) {
        msg("final halt failed; DMA state unsafe; power cycle required\n");
        return 0;
    }
    msg("final halt pass\n");
    snapshot();
    val("rockusb rounds ", S.rounds);
    clear_dma_registers();
    usb_service = 0;
    S.config = S.reported = S.bulk_phase = 0;
    hot_state = hot_jump = app_pending = reboot_pending = 0;
    usb_retry = 0;
    return 1;
}
