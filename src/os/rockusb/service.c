#include "internal.h"
#include "usb_identity.h"

unsigned storage_ready;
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
#if LOADER_DDR_RESIDENT
uint32_t loader_boot_cookie, loader_boot_limit;
unsigned boot_image_limit(void) {
    return loader_boot_cookie == LM_BOOT_COOKIE && loader_boot_limit == LM_DDR_IMAGE_MAX
               ? loader_boot_limit
               : LM_LOADER_LEGACY_MAX;
}
#elif LOADER_SELF_UPDATE
unsigned boot_image_limit(void) {
    return LM_LOADER_LEGACY_MAX;
}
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

int reboot_prepare(void) {
    if (!hot_cpu_ok() || reboot_pending || hot_jump || app_pending || hot_state == 1)
        return -1;
#if LOADER_DISPLAY
    if (app_display_state() == 1 && resident_display_off()) {
        msg("reboot refused: display shutdown failed; power cycle required\n");
        return -1;
    }
    if (app_display_state() == 3)
        return -1;
#endif
    return 0;
}

int shell_usb_busy(void) {
    return usb_service && ((config_reported && S.bulk_phase != 1) || (rk3588_dwc3_read(CNT) & 0xfffcu));
}

void usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    uint64_t hz, pc;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    extern const unsigned char _start[];
    pc = (uintptr_t)_start;
    raw_text("\r\n================= RK3588 OS =================\r\n");
    os_log_reset();
#ifdef LOADER_BUILD_TAG
    msg("Build tag: " LOADER_BUILD_TAG "\n");
#endif
#if LOADER_IRAM
    val("CODE472 entry ", pc);
#if LOADER_USB_DMA_IRAM
    msg("IRAM resident / USB DMA (eMMC ADMA stays DDR)\n");
    val("USB IRAM event ring ", RING);
    val("USB IRAM EP0 TRB ", USB_DMA_ADDR(0x200u));
    val("USB IRAM large buffer ", USB_LARGE_BUF);
#else
    msg("IRAM resident / DDR USB DMA (shared eMMC buffer)\n");
    val("USB DDR event ring ", RING);
    val("USB DDR EP0 TRB ", USB_DMA_ADDR(0x200u));
    val("USB DDR large buffer ", READ_BUF_ADDR);
#endif
#elif LOADER_DDR_RESIDENT
    debug_val("CODE472 entry ", pc);
    msg("OS: started in DDR\n");
    if (loader_log_verbose) {
        dec("Image upload capacity: ", HOT_MAX, " bytes");
        dec("Persistent boot capacity: ", boot_image_limit(), " bytes");
    }
#else
    debug_val("code472 base ", pc);
#endif
    debug_val("cntfrq before ", hz);
    debug_val("gsnpsid ", rk3588_dwc3_read(0xc120));
    /* BootROM 交接后可能清除 CNTFRQ_EL0；先恢复频率，不重置运行中的计数器。 */
    hz = 24000000u;
    __asm__ volatile("msr cntfrq_el0,%0; isb" ::"r"(hz) : "memory");
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    debug_val("cntfrq after ", hz);
    if (hz != 24000000u) {
        msg("cntfrq write fail\n");
        return;
    }
    uint64_t t = ticks();
    for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {
    }
    if (ticks() == t) {
        /* 复用已通过的 DDR CODE471 系统计数器启动序列。 */
        msg("counter stopped; init\n");
        static const unsigned off[] = {4, 0x14, 0x18, 8, 4};
        static const uint32_t v[] = {0, ~0u, ~0u, 0, 1};
        for (unsigned i = 0; i < 5; ++i) {
            *(volatile uint32_t *)(0xfd8c8000UL + off[i]) = v[i];
            barrier();
        }
        t = ticks();
        for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {
        }
        if (ticks() == t) {
            msg("timer fail\n");
            return;
        }
    }
    msg("Timer: 24 MHz [OK]\n");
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
            goto fail;
        }
    }
    /* UART Shell、存储与应用的初始化不依赖 USB 主机。 */
    msg("OS eMMC initialization begin\n");
    storage_ready = emmc_probe_identify() == 0;
    if (storage_ready)
        storage_ready = emmc_probe_bus8() == 0;
    if (!storage_ready)
        msg("emmc init or bus width failed\n");
    else
        msg("OS eMMC initialization complete\n");
    app_init_guards();
    barrier();
usb_start:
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
        goto shell_only;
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
        goto fail;
    }
#if LOADER_USB_MST23
    if (!usb_mst23_policy())
        goto fail;
#endif
    debug_val("USB2 UTMI width ", usb_phy_width);
    usb_hw_debug_value("GUSB2PHYCFG awake ", rk3588_dwc3_read(0xc200));
    unsigned pending = rk3588_dwc3_read(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("old count invalid\n");
        goto fail;
    }
    if (pending)
        rk3588_dwc3_write(CNT, pending);
    if (rk3588_dwc3_read(CNT) & 0xfffcu) {
        msg("old count not zero\n");
        goto fail;
    }
    for (int i = -16; i < 80; ++i)
        ring[i] = MARK;
    barrier();
    for (int i = -16; i < 80; ++i) {
        if (ring[i] != MARK) {
            msg("USB ring CPU test fail\n");
            goto fail;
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
        goto fail;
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
        goto fail;
    debug_msg("read buffer guard pass\n");
    debug_msg("hot slot 0x05000000; 64 kib\n");
    if (!cmd4(0, 9, 0, 0, 0))
        goto fail;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!cmd4(ep, 1, 64 << 3, (ep << 25) | (1 << 8) | (1 << 10), 0) || !cmd4(ep, 2, 1, 0, 0))
            goto fail;
    }
    for (unsigned ep = 2; ep <= 3; ++ep)
        if (!cmd4(ep, 2, 1, 0, 0))
            goto fail;
    rk3588_dwc3_write(0xc720, 3);
    if (!arm4())
        goto fail;
    debug_val("EP0 initial setup start result ", ep0_start_cmd[0]);
    usb_hw_debug_value("USB TXFIFO0 ", rk3588_dwc3_read(0xc300));
    usb_hw_debug_value("USB RXFIFO0 ", rk3588_dwc3_read(0xc380));
    debug_msg("USB EP0 TRB armed\n");
    usb_reg_capture(usb_reg_armed);
    usb_armed_valid = 1;
    rk3588_dwc3_write(DCTL, rk3588_dwc3_read(DCTL) | RUN);
    if (!LOADER_USB_LEGACY && !wait(DSTS, HALT, 0, 500))
        goto fail;
    usb_service = 1;
    msg("USB: waiting for host (" RK_USB_OS_ID ")\n");
    while (poll_ep()) {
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
        if (app_pending && S.bulk_phase == 5) {
            unsigned id = app_pending - 1;
            app_pending = 0;
            app_run(id, &storage_ready);
            if (!hot_cpu_ok())
                goto fail;
            S.bulk_phase = 1;
            if (!bulk_xfer(2, BULK_LEN))
                goto fail;
            shell_prompt();
        }
        shell_poll(shell_usb_busy(), shell_command);
        if (reboot_pending == 2 || usb_retry)
            break;
    }
    if (usb_probe_deadline) {
        rk3588_dwc3_write(0xc708, usb_probe_saved_mask);
        usb_probe_deadline = 0;
    }
    if (usb_retry) {
        /* Only pre-configuration retries are allowed; stop DMA first. */
        if (!rk3588_dwc3_halt() && !reset_device()) {
            usb_retry = 0;
            goto fail;
        }
        rk3588_dwc3_write(0xc720, 0);
        rk3588_dwc3_write(0xc408, 0x80000000u);
        rk3588_dwc3_write(0xc400, 0);
        rk3588_dwc3_write(0xc404, 0);
        usb_phy_width = usb_retry & 255u;
        usb_freeclk = !!(usb_retry & 256u);
        usb_grf_phystatus = !!(usb_retry & 512u);
        usb_retry = 0;
        delay(300);
        goto usb_start;
    }
    if (reboot_pending == 2) {
        reboot_pending = 0;
        delay(50);
        if (!rk3588_dwc3_halt()) {
            msg("reboot: USB halt not confirmed; refusing reset\n");
            goto fail;
        }
        system_reboot();
        goto fail;
    }
    if (hot_jump == 2 && hot_state == 2 && hot_cpu_ok() && hot_guards() &&
        hot_checksum() == hot_crc) {
        /* ACK/CSW 已完成；确认 USB 停止后清除旧 DMA 配置，再跳转。
         * 新 CODE472 的位置无关入口从 HOT_BASE 复制自身至链接地址，
         * 清 BSS 并重新枚举，不调用 DDR CODE471。 */
        debug_msg("hot run: stopping usb\n");
        delay(50);
        if (rk3588_dwc3_halt() && reset_device()) {
            rk3588_dwc3_write(0xc720, 0);
            rk3588_dwc3_write(0xc408, 0x80000000u);
            rk3588_dwc3_write(0xc400, 0);
            rk3588_dwc3_write(0xc404, 0);
            delay(300);
            debug_msg("hot run: usb halted; jumping\n");
            debug_val("hot entry ", HOT_BASE);
            debug_msg("hot ========== old loader end / jump to new code472 ==========\n");
            msg("hot update: starting new loader\n");
            uint64_t entry = HOT_BASE;
            __asm__ volatile(
                "dsb sy; ic iallu; dsb sy; isb; mov x0,xzr; mov x1,xzr; br %0" ::"r"(entry)
                : "x0", "x1", "memory");
            __builtin_unreachable();
        }
        msg("hot run halt failed; no jump\n");
    }
fail:
#if LOADER_DISPLAY
    if (app_display_state() == 1 && hot_cpu_ok())
        (void)resident_display_off();
#endif
    if (!rk3588_dwc3_halt() && !reset_device()) {
        msg("final halt failed; DMA state unsafe; power cycle required\n");
        return;
    }
    msg("final halt pass\n");
    snapshot();
    val("rockusb rounds ", S.rounds);
    rk3588_dwc3_write(0xc720, 0);
    rk3588_dwc3_write(0xc408, 0x80000000u);
    rk3588_dwc3_write(0xc400, 0);
    rk3588_dwc3_write(0xc404, 0);
    usb_service = 0;
    S.config = S.reported = S.bulk_phase = 0;
    hot_state = hot_jump = app_pending = 0;
shell_only:
    msg("USB unavailable; UART shell active\n");
    storage_summary();
    while (reboot_pending != 2 && !usb_retry)
        shell_poll(shell_usb_busy(), shell_command);
    if (usb_retry) {
        usb_phy_width = usb_retry & 255u;
        usb_freeclk = !!(usb_retry & 256u);
        usb_grf_phystatus = !!(usb_retry & 512u);
        usb_retry = 0;
        goto usb_start;
    }
    reboot_pending = 0;
    system_reboot();
}
