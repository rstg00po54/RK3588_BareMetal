/* 自研 DDR 后的 CODE472：DWC3 DDR DMA 事件环验证。
 * 组合已实测 eMMC 低速识别与 USB 驱动。
 * V10：保留 V9 热加载，测试 8-bit SDR eMMC。
 */
#include <stdint.h>
#include "rk3588_usb2_hw.h"
#include "usb_bot.h"
#include "usb_descriptors.h"
#include "dwc3_ep.h"
#define USB 0xfc000000UL
#ifndef LOADER_USB_LEGACY
#define LOADER_USB_LEGACY 0
#endif
#include "loader_platform.h"
#include "rockusb/runtime.h"
#include "rockusb/log.h"
#include "rockusb/reboot.h"
#include "rockusb/performance.h"
#include "app_manager.h"
#include "shell/shell.h"
#if LOADER_DDR_RESIDENT
#include "fs/fat32_service.h"
#endif
#define raw_text shell_raw_text
/* 旧单编译单元的内部调用名，仅保留在本文件及其 .inc 中。 */
#define put rockusb_log_put
#define msg rockusb_log_msg
#define val rockusb_log_val
#define number rockusb_log_number
#define dec rockusb_log_dec
#include "loader_crc32.h"
#define UART LOADER_UART_BASE
#include "loader_usb_memory.h"
#define RING USB_DMA_BASE
#define DCTL 0xc704
#define DSTS 0xc70c
#define CNT 0xc40c
#define RUN (1u << 31)
#define RESET (1u << 30)
#define HALT (1u << 22)
#define MARK 0xa5a5a5a5u

/* CODE472 独立入口，使用已在 DDR V6 验证的栈顶。 */
/* 组合版沿用已验证的 eMMC probe 重定位入口，主体在 0x03001000。 */
#include "loader_emmc.h"
#include "loader_read_buffer.h"
#include "emmc_write_window.h"
#include "emmc_erase_window.h"
#include "loader_log.h"
#include "emmc_write_perf.h"
#ifndef EMMC_MULTI_READ
#define EMMC_MULTI_READ 0
#endif
static unsigned storage_ready;
#if EMMC_WL_SECTORS
static uint32_t wl_lba;
static unsigned wl_count;
static uint64_t wl_begin, wl_payload_done, wl_storage_done;
static unsigned wl_perf_bytes, wl_perf_pending;
static struct rockusb_write_stats write_perf;
#endif
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
static unsigned write_staged, write_offset;
#endif
/* 独立 64 KiB DDR 读缓冲；与低地址事件环、0x03001000 主体和栈不重叠。 */
#define READ_MAX_SECTORS LOADER_READ_MAX_SECTORS
#define READ_BUF_ADDR LOADER_READ_BUF_ADDR
#define READ_BUF ((uint8_t *)READ_BUF_ADDR)
#define READ_PRE ((volatile uint32_t *)(READ_BUF_ADDR - 64))
#define READ_POST ((volatile uint32_t *)(READ_BUF_ADDR + READ_MAX_SECTORS * 512u))
static uint8_t sector_data[512];

/* 仅允许可信物理 USB 调试连接。沿用 SRAM 上传的顺序写入、
 * CRC32 校验、显式执行语义，不开放任意地址写入或 Flash 写入。 */
#define HOT_BASE LM_STAGE_BASE
#define HOT_MAX LM_LOADER_IMAGE_MAX
#if LOADER_DDR_RESIDENT
uint32_t loader_boot_cookie, loader_boot_limit;
static unsigned boot_image_limit(void) {
    return loader_boot_cookie == LM_BOOT_COOKIE && loader_boot_limit == LM_DDR_IMAGE_MAX
               ? loader_boot_limit
               : LM_LOADER_LEGACY_MAX;
}
#elif LOADER_SELF_UPDATE
static unsigned boot_image_limit(void) {
    return LM_LOADER_LEGACY_MAX;
}
#endif
#define HOT_CHUNK 512u
#define HOT_PRE ((volatile uint32_t *)(HOT_BASE - 64))
#define HOT_POST ((volatile uint32_t *)(HOT_BASE + HOT_MAX))
static unsigned hot_state, hot_size, hot_done, hot_jump;
static unsigned reboot_pending, app_pending;
static unsigned usb_service, usb_mmio_ok;
static unsigned usb_retry, usb_phy_width = 16, usb_freeclk = 0, usb_grf_phystatus;
static unsigned usb_events, usb_device_events;
static unsigned usb_sof_events, usb_probe_pending;
static unsigned usb_probe_frames, usb_probe_count, usb_probe_sof, usb_probe_saved_mask;
static uint64_t usb_probe_deadline;
static uint32_t ep0_start_cmd[2];
static unsigned ep0_modify_count;
static unsigned bulk_out_resource, usb_recoveries;
static uint32_t usb_trace[16];
static uint32_t hot_crc;

static int hot_guards(void) {
    for (unsigned i = 0; i < 16; ++i)
        if (HOT_PRE[i] != MARK || HOT_POST[i] != MARK)
            return 0;
    return 1;
}
static int hot_cpu_ok(void) {
    return app_cpu_ok();
}
static uint32_t hot_checksum(void) {
    return loader_crc32((const volatile uint8_t *)HOT_BASE, hot_size);
}

#include "rockusb/hardware.inc"
#include "rockusb/endpoints.inc"
#include "rockusb/performance.inc"
static int rock_csw(void) {
    volatile unsigned char *p = rock_in();
    usb_bot_encode_csw(p, S.tag, S.residue, (uint8_t)S.csw_status);
    S.bulk_phase = 3;
    S.in_len = USB_BOT_CSW_BYTES;
    return bulk_xfer(3, USB_BOT_CSW_BYTES);
}
static int rock_data(unsigned len) {
    S.residue = 0;
    S.csw_status = 0;
    S.bulk_phase = 2;
    S.in_len = len;
    return bulk_xfer(3, len);
}
static int app_install(unsigned id) {
    if (id >= DDR_APP_COUNT || hot_state != 2 || hot_done != hot_size || !hot_cpu_ok() ||
        !hot_guards() || hot_checksum() != hot_crc)
        return 0;
    return app_install_image(id, (const volatile uint8_t *)HOT_BASE, hot_size, hot_crc);
}
#include "rockusb/shell_commands.inc"

#include "rockusb/hotload_commands.inc"
#include "rockusb/write_test.inc"
#include "rockusb/bulk_protocol.inc"
#include "rockusb/control_events.inc"
void usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    uint64_t hz, pc;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    extern const unsigned char _start[];
    pc = (uintptr_t)_start;
    raw_text("\r\n=================RK3588 CODE472 LOADER======================\r\n");
    rockusb_log_reset();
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
    val("CODE472 entry ", pc);
    msg("DDR resident / DDR USB DMA\n");
    dec("Image upload capacity: ", HOT_MAX, " bytes");
    dec("Persistent boot capacity: ", boot_image_limit(), " bytes");
#else
    debug_val("code472 base ", pc);
#endif
    debug_val("cntfrq before ", hz);
    debug_val("gsnpsid ", rd(0xc120));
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
    if (rd(0xc120) == 0x5533300au) {
        usb_reg_capture(usb_reg_entry);
        usb_entry_valid = 1;
    }
    if (LOADER_USB_LEGACY && usb_entry_valid) {
        msg("USB legacy takeover reference\n");
        if (halt_device())
            delay(300);
        if (!reset_device()) {
            msg("legacy reset failed\n");
            goto fail;
        }
    }
    /* UART Shell、存储与应用的初始化不依赖 USB 主机。 */
    storage_ready = emmc_probe_identify() == 0;
    if (storage_ready)
        storage_ready = emmc_probe_bus8() == 0;
    if (!storage_ready)
        msg("emmc init or bus width failed\n");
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
    if (rd(0xc120) != 0x5533300au) {
        msg("usb id guard fail; UART only\n");
        goto shell_only;
    }
    usb_mmio_ok = 1;
    if (LOADER_USB_LEGACY) {
        /* Preserve the verified MaskROM takeover path. */
        delay(300);
        wr(0xc110, (rd(0xc110) & ~((3u << 12) | (1u << 11))) | (2u << 12));
        wr(0xc200, rd(0xc200) & ~((1u << 6) | (1u << 31)));
        usb_phy_width = (rd(0xc200) & (1u << 3)) ? 16u : 8u;
        usb_freeclk = !!(rd(0xc200) & (1u << 30));
        delay(2);
        wr(0xc700, rd(0xc700) & ~((127u << 3) | 7u | (1u << 22)));
        wr(0xc720, 0);
    } else if (!rk3588_usb2_hw_init(&usb_hw_io, usb_phy_width, usb_freeclk, usb_grf_phystatus)) {
        msg("USB HW init failed\n");
        goto fail;
    }
#if LOADER_USB_MST23
    if (!usb_mst23_policy())
        goto fail;
#endif
    debug_val("USB2 UTMI width ", usb_phy_width);
    usb_hw_debug_value("GUSB2PHYCFG awake ", rd(0xc200));
    unsigned pending = rd(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("old count invalid\n");
        goto fail;
    }
    if (pending)
        wr(CNT, pending);
    if (rd(CNT) & 0xfffcu) {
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
    msg("USB ring CPU test PASS\n");
    wr(0xc400, RING);
    wr(0xc404, 0);
    wr(0xc408, 0x80000100u);
    /* Vendor gadget event mask (no SOF/EOPF flood); legacy stays unchanged. */
    wr(0xc708, LOADER_USB_LEGACY ? 7u : 0x1e1fu);
    if (rd(0xc400) != RING || rd(0xc404) || (rd(0xc408) & 0xffffu) != 256u) {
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
    wr(0xc720, 3);
    if (!arm4())
        goto fail;
    debug_val("EP0 initial setup start result ", ep0_start_cmd[0]);
    usb_hw_debug_value("USB TXFIFO0 ", rd(0xc300));
    usb_hw_debug_value("USB RXFIFO0 ", rd(0xc380));
    debug_msg("USB EP0 TRB armed\n");
    usb_reg_capture(usb_reg_armed);
    usb_armed_valid = 1;
    wr(DCTL, rd(DCTL) | RUN);
    if (!LOADER_USB_LEGACY && !wait(DSTS, HALT, 0, 500))
        goto fail;
    usb_service = 1;
    msg("USB: waiting for host (2207:350b)\n");
    while (poll_ep()) {
        /* Short optional SOF event test. The normal event consumer
         * remains in charge of all DMA and EP0 traffic. */
        if (usb_probe_deadline && ticks() >= usb_probe_deadline) {
            wr(0xc708, usb_probe_saved_mask);
            usb_probe_deadline = 0;
            val("USB probe SOF delta ", usb_sof_events - usb_probe_sof);
            val("USB probe all events delta ", usb_events - usb_probe_count);
            val("USB probe frame before ", usb_probe_frames);
            val("USB probe frame after ", (rd(DSTS) >> 3) & 0x3fffu);
            val("USB probe bus error low ", rd(0xc130));
            val("USB probe bus error high ", rd(0xc134));
        }
        if (usb_probe_pending) {
            usb_probe_pending = 0;
            usb_probe_frames = (rd(DSTS) >> 3) & 0x3fffu;
            usb_probe_count = usb_events;
            usb_probe_sof = usb_sof_events;
            usb_probe_saved_mask = rd(0xc708);
            wr(0xc708, usb_probe_saved_mask | (1u << 7));
            val("USB probe DEVTEN ", rd(0xc708));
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
        wr(0xc708, usb_probe_saved_mask);
        usb_probe_deadline = 0;
    }
    if (usb_retry) {
        /* Only pre-configuration retries are allowed; stop DMA first. */
        if (!halt_device() && !reset_device()) {
            usb_retry = 0;
            goto fail;
        }
        wr(0xc720, 0);
        wr(0xc408, 0x80000000u);
        wr(0xc400, 0);
        wr(0xc404, 0);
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
        if (!halt_device()) {
            msg("reboot: USB halt not confirmed; refusing reset\n");
            goto fail;
        }
        rockusb_system_reboot();
        goto fail;
    }
    if (hot_jump == 2 && hot_state == 2 && hot_cpu_ok() && hot_guards() &&
        hot_checksum() == hot_crc) {
        /* ACK/CSW 已完成；确认 USB 停止后清除旧 DMA 配置，再跳转。
         * 新 CODE472 的位置无关入口从 HOT_BASE 复制自身至链接地址，
         * 清 BSS 并重新枚举，不调用 DDR CODE471。 */
        debug_msg("hot run: stopping usb\n");
        delay(50);
        if (halt_device() && reset_device()) {
            wr(0xc720, 0);
            wr(0xc408, 0x80000000u);
            wr(0xc400, 0);
            wr(0xc404, 0);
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
    if (!halt_device() && !reset_device()) {
        msg("final halt failed; DMA state unsafe; power cycle required\n");
        return;
    }
    msg("final halt pass\n");
    snapshot();
    val("rockusb rounds ", S.rounds);
    wr(0xc720, 0);
    wr(0xc408, 0x80000000u);
    wr(0xc400, 0);
    wr(0xc404, 0);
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
    rockusb_system_reboot();
}
