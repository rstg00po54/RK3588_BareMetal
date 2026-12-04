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
static struct {
    uint64_t requests, bytes, usb_out, prepare, program, ready, verify, storage, csw, total, first, last;
    uint64_t fill, readback, compare, policy_cached, policy, descriptor;
    uint64_t fresh_policy, cached_policy, ext_prepare, ext_dma, ext_compare;
    uint64_t policy_status, policy_cmd23, timing_reset, max_policy;
} write_perf;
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
    return loader_boot_cookie==LM_BOOT_COOKIE && loader_boot_limit==LM_DDR_IMAGE_MAX ?
        loader_boot_limit : LM_LOADER_LEGACY_MAX;
}
#else
static unsigned boot_image_limit(void) { return LM_LOADER_LEGACY_MAX; }
#endif
#define HOT_CHUNK 512u
#define HOT_PRE ((volatile uint32_t *)(HOT_BASE - 64))
#define HOT_POST ((volatile uint32_t *)(HOT_BASE + HOT_MAX))
static unsigned hot_state, hot_size, hot_done, hot_jump;
static unsigned reboot_pending;
static unsigned usb_service, usb_mmio_ok;
static unsigned usb_retry, usb_phy_width=16, usb_freeclk=0, usb_grf_phystatus;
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
        if (HOT_PRE[i] != MARK || HOT_POST[i] != MARK) return 0;
    return 1;
}
static int hot_cpu_ok(void) {
    uint64_t el, sctlr;
    __asm__ volatile("mrs %0, CurrentEL; mrs %1, sctlr_el3" : "=r"(el), "=r"(sctlr));
    return el == 12 && !(sctlr & 5u);
}
static uint32_t hot_checksum(void) {
    return loader_crc32((const volatile uint8_t *)HOT_BASE, hot_size);
}

static inline void barrier(void) {
    loader_dsb();
}
static uint32_t rd(unsigned off) {
    return loader_mmio_read32(USB + off);
}
static void wr(unsigned off, uint32_t v) {
    loader_mmio_write32(USB + off, v);
    barrier();
}
static uint64_t ticks(void) {
    return loader_counter_ticks();
}
static void put(char c) {
    loader_uart_putc(c, 100000u, 0u);
}
/* val() 分两次调用 msg，中间直接打印十六进制；每行只加一次前缀。 */
static unsigned log_line_start = 1;
static void msg(const char *s) {
    while (*s) {
        if (*s == '\n') {
            put('\r');
            put('\n');
            ++s;
            log_line_start = 1;
            continue;
        }
        if (log_line_start) {
            const char *prefix = (s[0] == 'h' && s[1] == 'o' &&
                                  s[2] == 't' && s[3] == ' ') ?
                                  "[hotload] " : "[loader] ";
            while (*prefix) put(*prefix++);
            log_line_start = 0;
        }
        put(*s++);
    }
}
static void val(const char *s, uint64_t v) {
    msg(s);
    for (int i = 60; i >= 0; i -= 4)
        put("0123456789abcdef"[(v >> i) & 15]);
    msg("\n");
}
static void number(uint64_t n) {
    char digits[20];
    unsigned i = 0;
    do { digits[i++] = '0' + n % 10u; n /= 10u; } while (n);
    while (i) put(digits[--i]);
}
static void dec(const char *s, uint64_t n, const char *suffix) {
    msg(s); number(n); msg(suffix); msg("\n");
}
#define debug_val(...) do { if (loader_log_verbose) val(__VA_ARGS__); } while (0)
#define debug_msg(s) do { if (loader_log_verbose) msg(s); } while (0)
static int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if ((rd(off) & mask) == want) return 1;
        if (ticks() - t >= (uint64_t)ms * 24000) break;
    }
    val("timeout reg ", off);
    val("timeout val ", rd(off));
    return 0;
}
static void delay(unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - t >= (uint64_t)ms * 24000) break;
}
/* Shared GRF read helpers, used by snapshot and hardware module. */
#define USB2_GRF 0xfd5d0000ul
static uint32_t soc_read(uintptr_t a) {
    return *(volatile uint32_t *)a;
}
static void soc_mask(uintptr_t a,uint32_t mask,uint32_t value) {
    *(volatile uint32_t *)a=(mask<<16)|(value&mask);
    barrier();
}
/* Whitelist of documented/read-only configuration and status addresses.
 * Capture without UART output so enumeration timing is not changed by logs.
 * Entry is CODE472 entry, after CODE471 handoff, not raw BootROM state. */
static const uint32_t usb_reglist[] = {
    0xfd5ac01c, 0xfd5d0000, 0xfd5d0004, 0xfd5d0008, 0xfd5d000c,
    0xfd5d0010, 0xfd5d00c0, 0xfd7c08a8, 0xfd7c0928, 0xfd7c0aa8, 0xfd7c0b20,
    0xfd7f0338, 0xfd7f0810, 0xfd7f0a10,
    0xfc00c100, 0xfc00c104, 0xfc00c110, 0xfc00c11c, 0xfc00c120, 0xfc00c12c, 0xfc00c130, 0xfc00c134, 0xfc00c164,
    0xfc00c140, 0xfc00c144, 0xfc00c148, 0xfc00c14c, 0xfc00c150,
    0xfc00c200, 0xfc00c2c0, 0xfc00c300, 0xfc00c304, 0xfc00c380,
    0xfc00c400, 0xfc00c404, 0xfc00c408, 0xfc00c40c,
    0xfc00c700, 0xfc00c704, 0xfc00c708, 0xfc00c70c, 0xfc00c720,
    0xfc00c80c, 0xfc00c81c
};
#define USB_REG_N (sizeof(usb_reglist)/sizeof(usb_reglist[0]))
static uint32_t usb_reg_entry[USB_REG_N], usb_reg_armed[USB_REG_N];
static unsigned usb_entry_valid, usb_armed_valid;
static void usb_reg_capture(uint32_t *dst) {
    for (unsigned i=0;i<USB_REG_N;++i) dst[i]=soc_read(usb_reglist[i]);
}
static void usb_reg_compare(void) {
    msg(LOADER_USB_LEGACY ? "USB snapshot legacy takeover\n" : "USB snapshot current initialization\n");
    if (!usb_entry_valid || !usb_armed_valid) {
        msg("USB snapshot incomplete\n");
        return;
    }
    msg("USBREG address / entry / armed / live (hex)\n");
    for (unsigned i=0;i<USB_REG_N;++i) {
        uint32_t v[4]={usb_reglist[i],usb_reg_entry[i],usb_reg_armed[i],
                       soc_read(usb_reglist[i])};
        msg("USBREG ");
        for (unsigned j=0;j<4;++j) {
            for (int b=28;b>=0;b-=4) put("0123456789abcdef"[(v[j]>>b)&15u]);
            if (j!=3) put(' ');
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
    static const uintptr_t addr[]={0xfe03009cu,0xfe03809cu};
    uint32_t saved[2];
    if ((rd(DCTL)&RUN) || !(rd(DSTS)&HALT)) {
        msg("USB MST23 policy refused: controller not halted\n");
        return 0;
    }
    for (unsigned i=0;i<2;++i) {
        saved[i]=soc_read(addr[i]);
        debug_val("USB MST23 before ",((uint64_t)addr[i]<<32)|saved[i]);
        if ((saved[i]&0xffff0000u)!=0xffff0000u ||
            ((saved[i]&0xffffu)!=0xffffu && (saved[i]&0xffffu)!=0)) {
            val("USB MST23 unexpected value ",((uint64_t)addr[i]<<32)|saved[i]);
            msg("USB MST23 unexpected baseline; no write\n");
            return 0;
        }
    }
    for (unsigned i=0;i<2;++i) {
        if (saved[i]&0xffffu)
            *(volatile uint32_t *)addr[i]=saved[i]&0xffff0000u;
        barrier();
        uint32_t got=soc_read(addr[i]);
        debug_val("USB MST23 after ",((uint64_t)addr[i]<<32)|got);
        if (got!=(saved[i]&0xffff0000u)) {
            val("USB MST23 failed readback ",((uint64_t)addr[i]<<32)|got);
            for (unsigned j=0;j<=i;++j) {
                *(volatile uint32_t *)addr[j]=saved[j];
                barrier();
                val("USB MST23 rollback ",((uint64_t)addr[j]<<32)|soc_read(addr[j]));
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
    } fw[] = {
        {0xfe030000u,16,42,1},
        {0xfe038000u,8,43,1},
        {0xfe010000u,16,2,4}
    };
    msg("USB DMA firewall read-only address/value\n");
    for (unsigned k=0;k<sizeof(fw)/sizeof(fw[0]);++k) {
        for (unsigned group=0;group<3;++group) {
            unsigned n=group==0?fw[k].regions:group==1?fw[k].masters:fw[k].controls;
            unsigned off=group==0?0:group==1?0x40:0xf0;
            for (unsigned i=0;i<n;++i) {
                uint32_t a=fw[k].base+off+i*4;
                uint32_t v=soc_read(a);
                val("FW address/value ",((uint64_t)a<<32)|v);
            }
        }
    }
    val("USB DMA bus error low ",rd(0xc130));
    val("USB DMA bus error high ",rd(0xc134));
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
        if (rd(DSTS) & HALT) return 1;
        unsigned n = rd(CNT) & 0xfffcu;
        if (n && n <= 256) wr(CNT, n);
        if (ticks() - t >= 12000000u) break;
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
static const struct rk3588_usb2_io usb_hw_io = {
    .read=rd, .write=wr, .soc_read=soc_read, .soc_mask=soc_mask,
    .delay_ms=delay, .halt=halt_device, .device_reset=reset_device,
    .log=msg, .value=val, .debug_value=usb_hw_debug_value
};

/* 保留 V2 的事件环，独立的固定 DDR TRB、SETUP、DATA 和状态区域。 */
#define ring4 ((volatile uint32_t *)RING)
#define trb4 ((volatile uint32_t *)USB_DMA_ADDR(0x200u))
#define setup4 ((volatile unsigned char *)USB_DMA_ADDR(0x240u))
#define data4 ((volatile unsigned char *)USB_DMA_ADDR(0x280u))
struct epstate {
    unsigned cursor, phase, config, reported, status_ep, three;
    unsigned setups, resets, connects, stalls;
    unsigned speed, bulk_phase, rounds;
    uint32_t tag, residue;
    unsigned in_len, csw_status, opcode;
};
#define S (*(volatile struct epstate *)USB_DMA_ADDR(0x300u))
#define cursor4 S.cursor
#define phase4 S.phase
#define config4 S.config
#define config_reported S.reported
#define status_ep4 S.status_ep
#define three4 S.three
#define setups4 S.setups
#define resets4 S.resets
#define connects4 S.connects
#define stalls4 S.stalls
static void usb_diag(void) {
    snapshot();
    val("GCTL ",rd(0xc110));
    val("GUCTL1 ",rd(0xc11c));
    val("GBUSERRADDR0 ",rd(0xc130));
    val("GBUSERRADDR1 ",rd(0xc134));
    val("GDBGLTSSM ",rd(0xc164));
    val("SOF events ",usb_sof_events);
    val("GUSB2PHYCFG ",rd(0xc200));
    val("DCFG ",rd(0xc700));
    val("DEVTEN ",rd(0xc708));
    val("DALEPENA ",rd(0xc720));
    val("DEPCMD0 ",rd(0xc80c));
    val("DEPCMD1 ",rd(0xc81c));
    val("EP0 OUT start result ",ep0_start_cmd[0]);
    val("EP0 IN start result ",ep0_start_cmd[1]);
    val("EP0 OUT resource ",(ep0_start_cmd[0]>>16)&127u);
    val("EP0 IN resource ",(ep0_start_cmd[1]>>16)&127u);
    val("EP0 connect modify count ",ep0_modify_count);
    val("USB idle recoveries ",usb_recoveries);
    val("Bulk OUT resource ",bulk_out_resource);
    val("GTXFIFOSIZ0 ",rd(0xc300));
    val("GTXFIFOSIZ1 ",rd(0xc304));
    val("GRXFIFOSIZ0 ",rd(0xc380));
    val("GSBUSCFG0 ",rd(0xc100));
    val("GSBUSCFG1 ",rd(0xc104));
    val("GUSB3PIPECTL0 ",rd(0xc2c0));
    val("USB3OTG0 CON1 ",soc_read(0xfd5ac01cul));
    val("USB2 UTMI status ",soc_read(USB2_GRF+0xc0));
    val("link state ",(rd(DSTS)>>18)&15u);
    val("frame ",(rd(DSTS)>>3)&0x3fffu);
    val("UTMI width ",usb_phy_width);
    val("UTMI free clock ",usb_freeclk);
    val("events total ",usb_events);
    val("device events ",usb_device_events);
    val("bus resets ",resets4);
    val("connects ",connects4);
    val("setup requests ",setups4);
    val("EP0 phase ",phase4);
    val("EP0 TRB size ",trb4[2]);
    val("EP0 TRB ctrl ",trb4[3]);
    for (unsigned i=0;i<usb_events && i<16;++i)
        val("initial event ",usb_trace[i]);
}
static const struct dwc3_ep_io ep_io = {
    .read=rd, .write=wr, .wait=wait, .error=val
};
static int cmd4(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2) {
    uint32_t result;
    if (!dwc3_ep_command(&ep_io, LOADER_USB_LEGACY, ep, cmd, p0, p1, p2, &result))
        return 0;
    if (ep<2 && cmd==6) ep0_start_cmd[ep]=result;
    if (ep==2 && cmd==6) bulk_out_resource=(result>>16)&127u;
    return 1;
}

static int xfer4(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type) {
    uint64_t a = (uintptr_t)buf, t = (uintptr_t)trb4;
    dwc3_trb_prepare(trb4, a, len, type);
    __asm__ volatile("dsb sy" ::: "memory");
    return cmd4(ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
}

/* EP1 OUT/IN 对应物理端点 2/3；各有独立 TRB 和缓冲区。 */
#define BULK_LEN 512u
#define BULK_OUT ((volatile uint32_t *)USB_DMA_ADDR(0x800u))
#define BULK_IN ((volatile uint32_t *)USB_DMA_ADDR(0xc00u))
#define OUT_TRB ((volatile uint32_t *)USB_DMA_ADDR(0x400u))
#define IN_TRB ((volatile uint32_t *)USB_DMA_ADDR(0x440u))
static int bulk_guards(void) {
    for (unsigned j = 0; j < 16; ++j) {
        if (((volatile uint32_t *)USB_DMA_ADDR(0x7c0u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xa00u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xbc0u))[j] != MARK ||
            ((volatile uint32_t *)USB_DMA_ADDR(0xe00u))[j] != MARK) return 0;
    }
    return 1;
}
static int read_guards(void) {
    for (unsigned j = 0; j < 16; ++j) {
        if (READ_PRE[j] != MARK || READ_POST[j] != MARK) return 0;
#if LOADER_USB_DMA_IRAM
        if (((volatile uint32_t *)(USB_LARGE_BUF-64))[j] != MARK ||
            ((volatile uint32_t *)(USB_LARGE_BUF+READ_MAX_SECTORS*512u))[j] != MARK)
            return 0;
#endif
    }
    return 1;
}
static int bulk_xfer(unsigned ep, unsigned len) {
    /* A rejected data-IN CBW can terminate its data stage with a
     * zero-length IN packet, then return a failed CSW. Never accept
     * a zero-length OUT or use ZLP for ordinary successful reads. */
    if ((ep != 2 && ep != 3) ||
        (!len && (ep != 3 || S.bulk_phase != 2 || !S.csw_status ||
                  S.in_len != 0 || !S.residue)) ||
        len > (ep == 2 ? BULK_LEN : READ_MAX_SECTORS * 512u)) return 0;
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    uintptr_t a = ep == 3 && len > BULK_LEN ? READ_BUF_ADDR :
                  (uintptr_t)(ep == 2 ? BULK_OUT : BULK_IN);
#if LOADER_USB_DMA_IRAM
    /* The eMMC master keeps the proven DDR ADMA area. CPU copies
     * finished data to IRAM, so USB never accesses DDR. */
    if (ep == 3 && len > BULK_LEN) {
        if (!read_guards()) return 0;
        const volatile uint8_t *src = (const volatile uint8_t *)READ_BUF_ADDR;
        volatile uint8_t *dst = (volatile uint8_t *)USB_LARGE_BUF;
        for (unsigned i=0;i<len;++i) dst[i]=src[i];
        barrier();
        if (!read_guards()) return 0;
        a=USB_LARGE_BUF;
    }
#endif
    uintptr_t t = (uintptr_t)trb;
    dwc3_trb_prepare(trb, a, len, 1);
    barrier();
    return cmd4(ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
}
#if EMMC_WL_SECTORS
/* 仅 phase 7 的完整 WRITE_LBA payload 使用共享缓冲，包含单扇区。 */
static int wl_out(unsigned len) {
    if (S.bulk_phase != 7 || !len || len > READ_MAX_SECTORS * 512u ||
        len != wl_count * 512u || !read_guards()) return 0;
    dwc3_trb_prepare(OUT_TRB, READ_BUF_ADDR, len, 1);
    barrier();
    uintptr_t t = (uintptr_t)OUT_TRB;
    return cmd4(2, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
}
#endif
static void storage_summary(void) {
    if (!storage_ready || !emmc_probe_card()) { msg("eMMC: unavailable; hotload only\n"); return; }
#if defined(LOADER_COLD_RW_TEST) && LOADER_COLD_RW_TEST
    msg("Cold RW scratch only: LBA 65536..66559; boot area protected\n");
#endif
#if EMMC_ERASE_TEST
    unsigned group = emmc_probe_erase_group();
    const struct rk3588_mmc_card *ec = emmc_probe_card();
    if (emmc_erase_window_ok(EMMC_ERASE_TEST_LBA, ec->sectors, group,
                             EMMC_ERASE_TEST_LBA, group)) {
        if (EMMC_ERASE_FULL_USER) msg("Erase: full user area enabled (aligned requests)\n");
        dec("Erase enabled at LBA: ", EMMC_ERASE_TEST_LBA, "");
        dec("Erase count: ", group, " sectors");
    } else msg("Erase disabled: group unknown or window invalid\n");
#endif
#if EMMC_WL_SECTORS
    msg("eMMC: rl / wl enabled (restricted range)\n");
    dec("Write start LBA: ", EMMC_WRITE_TEST_LBA, "");
    dec("Write sectors: ", EMMC_WL_SECTORS, "");
#if EMMC_WL_DMA_EXT_CSD
    msg("Write policy: ADMA2 EXT_CSD\n");
#endif
#if EMMC_WL_FAST_VERIFY
#if EMMC_WL_TUNED_VERIFY
#if EMMC_WL_CACHE_VERIFY
    msg("Write verification: batch ADMA2 + scoped DCache\n");
#else
    msg("Write verification: batch ADMA2 + paired memory\n");
#endif
#else
    msg("Write verification: batch ADMA2\n");
#endif
#else
    msg("Write verification: sector-by-sector PIO\n");
#endif
#elif defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    msg("eMMC: rl enabled; private 4-sector write test only\n");
    dec("Test start LBA: ", EMMC_WRITE_TEST_LBA, "");
#else
    msg("eMMC: read-only (rl)\n");
#endif
}
static int bulk_start(void) {
    unsigned mps = S.speed == 0 ? 512 : 64;
    uint32_t fifo = rd(0xc304);
    debug_val("tx fifo1 ", fifo);
    if (!(fifo & 0xffffu)) {
        msg("bulk fifo1 empty\n");
        return 0;
    }
    for (unsigned ep = 2; ep <= 3; ++ep) {
        unsigned p0 = (2u << 1) | (mps << 3) | (ep == 3 ? (1u << 17) : 0);
        unsigned p1 = (ep << 25) | (1u << 8) | (1u << 10);
        if (!cmd4(ep, 1, p0, p1, 0)) {
            val("bulk config fail ep ", ep);
            return 0;
        }
    }
    wr(0xc720, 15);
    S.bulk_phase = 1;
    if (!bulk_xfer(2, BULK_LEN)) return 0;
    msg(S.speed == 0 ? "USB: High Speed (480 Mbps) [OK]\n" : "USB: Full Speed (12 Mbps) [OK]\n");
    msg("RockUSB: ready\n");
    storage_summary();
    return 1;
}
/* USB BOT 的 CBW=31 字节、CSW=13 字节，均为小端字段。
 * OUT TRB 按最大包长提交，短包完成后从残余长度计算真实长度。
 * V5 不声明任何存储能力，也不伪造芯片/Flash 信息。 */
static volatile unsigned char *rock_in(void) { return (volatile unsigned char *)BULK_IN; }
/* RockUSB 私有字段继续采用同一小端编解码接口。 */
#define get_le usb_bot_get_le32
#define put_le usb_bot_put_le32
#if EMMC_ADMA_FAST
/* 只在完成的 RockUSB 读请求中累计时间；不增加逐请求串口输出。
 * 单核轮询，CBW -> eMMC -> USB IN -> CSW -> 下一个 CBW 串行拥有缓冲。 */
static struct {
    uint64_t requests, bytes, dma, storage, usb_in, csw, total;
    uint64_t first, last, max_dma;
} read_perf;
static uint64_t perf_begin, perf_data, perf_csw, perf_dma;
static unsigned perf_bytes, perf_active;
static void perf_raw(void) {
    val("perf timer hz ", 24000000u);
    val("perf read requests ", read_perf.requests);
    val("perf bytes ", read_perf.bytes);
    val("perf dma ticks ", read_perf.dma);
    val("perf storage ticks ", read_perf.storage);
    val("perf usb in ticks ", read_perf.usb_in);
    val("perf csw ticks ", read_perf.csw);
    val("perf total ticks ", read_perf.total);
    val("perf max dma ticks ", read_perf.max_dma);
    val("perf span ticks ", read_perf.requests ? read_perf.last - read_perf.first : 0);
}
static void ms(const char *s, uint64_t t) {
    uint64_t us = t / 24u;
    msg(s); number(us / 1000u); put('.');
    unsigned frac = (unsigned)(us % 1000u);
    put('0' + frac / 100u); put('0' + frac / 10u % 10u); put('0' + frac % 10u);
    msg(" ms\n");
}
static void perf_show(void) {
    dec("Read requests: ", read_perf.requests, "");
    dec("Read bytes: ", read_perf.bytes, " B");
    ms("eMMC DMA: ", read_perf.dma);
    ms("Storage total: ", read_perf.storage);
    ms("USB data IN: ", read_perf.usb_in);
    ms("USB status (CSW): ", read_perf.csw);
    ms("Slowest DMA: ", read_perf.max_dma);
    ms("Request total: ", read_perf.total);
    ms("Device elapsed: ", read_perf.requests ? read_perf.last - read_perf.first : 0);
}
#if EMMC_WL_SECTORS
static void perf_write_show(void) {
    dec("Write requests: ", write_perf.requests, "");
    dec("Write bytes: ", write_perf.bytes, " B");
    ms("USB data OUT: ", write_perf.usb_out);
    ms("Prepare: ", write_perf.prepare);
    ms("  Card policy checks: ", write_perf.policy);
    ms("    Fresh policy: ", write_perf.fresh_policy);
    ms("    Cached policy: ", write_perf.cached_policy);
    ms("    EXT_CSD transfer: ", write_perf.ext_dma);
#if EMMC_WL_DMA_EXT_CSD
    ms("    EXT_CSD buffer/descriptor: ", write_perf.ext_prepare);
    ms("    EXT_CSD field checks: ", write_perf.ext_compare);
#endif
    ms("    CMD13 pre-check: ", write_perf.policy_status);
    ms("    Slowest policy check: ", write_perf.max_policy);
    ms("  Timing reset (outside prepare): ", write_perf.timing_reset);
    ms("  DMA descriptor setup: ", write_perf.descriptor);
    ms("eMMC program (DMA + busy): ", write_perf.program);
    ms("Card ready check: ", write_perf.ready);
    ms("Readback verification: ", write_perf.verify);
#if EMMC_WL_FAST_VERIFY
    ms("  Buffer preparation: ", write_perf.fill);
    ms("  Readback DMA + status: ", write_perf.readback);
    ms("  Memory comparison: ", write_perf.compare);
#endif
#if EMMC_WL_TUNED_VERIFY
    dec("Reused EXT_CSD checks: ", write_perf.policy_cached, " requests");
#if EMMC_WL_COMPACT_POLICY
    dec("CMD23 replaces pre-CMD13: ", write_perf.policy_cmd23, " requests");
#endif
#endif
    ms("Storage total: ", write_perf.storage);
    ms("USB status (CSW): ", write_perf.csw);
    ms("Request total: ", write_perf.total);
    ms("Device elapsed: ", write_perf.requests ? write_perf.last - write_perf.first : 0);
}
#endif
static void perf_clear(void) {
    read_perf = (__typeof__(read_perf)){0};
    perf_active = 0;
#if EMMC_WL_SECTORS
    write_perf = (__typeof__(write_perf)){0};
    wl_perf_pending = 0;
#endif
    msg("perf cleared\n");
}
#endif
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
#include "ddr_shell.h"

/* 私有 CBW 命令 d0..d8，非原厂 rkdeveloptool 扩展。
 * d0: size/crc32 (CDB+1/+5 LE); d1: offset LE + 512B OUT;
 * d2: verify; d3: run after CSW; d4: 20B status IN.
 * 状态 0 idle, 1 receiving, 2 verified, 3 invalid. */
static int hot_command(const volatile unsigned char *p, unsigned op) {
    if (p[14] != 16 || !hot_cpu_ok() || !hot_guards()) return 0;
    if (op == 0xd4 && p[12] == 0x80 && S.residue == 20) {
        volatile unsigned char *out = rock_in();
        put_le(out, hot_state);
        put_le(out + 4, hot_size);
        put_le(out + 8, hot_done);
        put_le(out + 12, hot_crc);
        put_le(out + 16, (uint32_t)HOT_BASE);
        return rock_data(20);
    }
    /* 固定大小状态快照：不改变 UART 输入缓冲，不执行任意内存命令。 */
    if (op == 0xd7 && p[12] == 0x80 && S.residue == 128) {
        volatile unsigned char *out = rock_in();
        const struct rk3588_mmc_card *card = storage_ready ? emmc_probe_card() : 0;
        for (unsigned i = 0; i < 128; ++i) out[i] = 0;
        put_le(out, 0x31534852u); /* RHS1 */
        put_le(out + 4, config4);
        put_le(out + 8, storage_ready);
        put_le(out + 12, card ? card->sectors : 0);
        put_le(out + 16, hot_state);
        put_le(out + 20, app_mipi_used);
        put_le(out + 24, rd(DCTL));
        put_le(out + 28, rd(DSTS));
        put_le(out + 32, rd(CNT));
        put_le(out + 36, 0x1101);
        for (unsigned id = 0; id < DDR_APP_COUNT; ++id) {
            unsigned off = 40 + 16 * id;
            put_le(out + off, apps[id].size);
            put_le(out + off + 4, apps[id].crc);
            put_le(out + off + 8, apps[id].runs);
            put_le(out + off + 12, apps[id].result);
        }
#if LOADER_DISPLAY
        put_le(out + 88, 0x31505344u); /* DSP1 */
        put_le(out + 92, resident_display_state);
#endif
        put_le(out + 96, 0x31545352u); /* RST1 */
#if LOADER_SELF_UPDATE
        put_le(out + 100, 0x31445055u); /* UPD1 */
#if LOADER_DDR_RESIDENT
        put_le(out + 104, 0x32445055u); /* UPD2 layout capability */
        put_le(out + 108, HOT_MAX);
        put_le(out + 112, boot_image_limit());
#endif
#endif
        return rock_data(128);
    }
    if (p[12] != 0) return 0;
    if (op == 0xd1 && S.residue == HOT_CHUNK) {
        unsigned offset = get_le(p + 16);
        if (hot_state != 1 || offset != hot_done ||
            hot_done > hot_size || HOT_CHUNK > hot_size - hot_done)
            return 0;
        S.bulk_phase = 4;
        return bulk_xfer(2, HOT_CHUNK);
    }
    if (S.residue) return 0;
#if LOADER_DISPLAY
    if (op == 0xdd) {
        unsigned action=get_le(p+16);
        if ((action==1 && !resident_display_on()) ||
            (action==2 && !resident_display_off())) S.csw_status=0;
        return rock_csw();
    }
#endif
    if (op == 0xde) {
        if (!reboot_prepare()) { reboot_pending=1; S.csw_status=0; }
        return rock_csw();
    }
#if LOADER_SELF_UPDATE
    if (op == 0xdf) {
        unsigned size=get_le(p+20);
        uint32_t crc=get_le(p+24);
        unsigned ready=hot_state==2 && hot_size==size && hot_done==size &&
            size>=512u && size<=HOT_MAX && size<=boot_image_limit() && !(size%512u) && hot_crc==crc &&
            get_le(p+16)==0x31445055u && storage_ready && !app_mipi_used &&
            !app_pending && !hot_jump && !reboot_pending && read_guards() &&
            hot_checksum()==crc &&
            *(const volatile uint32_t *)HOT_BASE==0xd5034fdfu;
        hot_state=3; /* one-shot commit, including failure */
        if (!ready) { msg("Loader update refused: stage or state invalid\n"); return rock_csw(); }
        if (emmc_probe_install_loader((const volatile uint8_t *)HOT_BASE,size,crc) ||
            !read_guards() || !hot_guards()) {
            storage_ready=0;
            msg("Loader update failed; do not reboot before rescue\n");
            return rock_csw();
        }
        S.csw_status=0;
        msg("Loader update verified; reboot separately\n");
        return rock_csw();
    }
#endif
    if (op == 0xd8) {
        raw_text("\033[2J\033[H");
        shell_prompt();
        S.csw_status = 0;
    } else if (op == 0xd5) {
        if (app_install(get_le(p + 16))) S.csw_status = 0;
    } else if (op == 0xd6) {
        unsigned id = get_le(p + 16);
        if (app_can_run(id)) {
            app_pending = id + 1;
            S.csw_status = 0;
        }
    } else if (op == 0xd0) {
        unsigned size = get_le(p + 16);
        hot_state = 3;
        hot_done = hot_size = 0;
        if (size >= HOT_CHUNK && size <= HOT_MAX && !(size % HOT_CHUNK)) {
            hot_size = size;
            hot_crc = get_le(p + 20);
            hot_state = 1;
            S.csw_status = 0;
            dec("hot upload: ", hot_size, " bytes");
        }
    } else if (op == 0xd2) {
        if (hot_state == 1 && hot_done == hot_size) {
            barrier();
            uint32_t crc = hot_checksum();
            debug_val("hot crc32 ", crc);
            hot_state = crc == hot_crc ? 2 : 3;
            if (hot_state == 2) {
                S.csw_status = 0;
                msg("hot upload: CRC32 [OK]\n");
            }
        }
    } else if (op == 0xd3) {
        /* 显示初始化后不能通过热更新绕过冷态保护或丢失 DMA 所有权。 */
        if (app_mipi_used) { msg("hot run refused: display touched; cold boot required\n"); return rock_csw(); }
        if (hot_state == 2 && hot_done == hot_size && hot_size &&
            hot_checksum() == hot_crc &&
            *(const volatile uint32_t *)HOT_BASE == 0xd5034fdfu) {
            S.csw_status = 0;
            hot_jump = 1;
        }
    }
    return rock_csw();
}

#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
/* 私有测试协议 d9=512B 分段上传，da=显式 CRC32 写入，db=窗口/CID。
 * 不支持 rkdeveloptool wl，也不允许改动窗口以外的 LBA。 */
static int write_test_command(const volatile unsigned char *p, unsigned op) {
    const struct rk3588_mmc_card *card = emmc_probe_card();
    if (!storage_ready || !card || !hot_cpu_ok() || !read_guards() ||
        p[14] != 16 || EMMC_WRITE_TEST_LBA >= card->sectors ||
        4u > card->sectors - EMMC_WRITE_TEST_LBA) return 0;
    if (op == 0xdb && p[12] == 0x80 && S.residue == 28) {
        volatile unsigned char *out = rock_in();
        put_le(out, 0x31545745u);
        put_le(out + 4, EMMC_WRITE_TEST_LBA);
        put_le(out + 8, 4);
        for (unsigned i = 0; i < 4; ++i) put_le(out + 12 + 4*i, card->cid[i]);
        return rock_data(28);
    }
    if (op == 0xd9 && p[12] == 0 && S.residue == 512) {
        unsigned n = get_le(p + 16);
        if (!n) write_staged = 0;
        if (n >= 4 || n != write_staged) return 0;
        write_offset = n;
        S.bulk_phase = 6;
        return bulk_xfer(2, 512);
    }
    if (op == 0xda && p[12] == 0 && !S.residue) {
        uint32_t lba = get_le(p + 16), count = get_le(p + 20);
        uint32_t expected = get_le(p + 24);
        unsigned staged = write_staged;
        write_staged = 0; /* 一次性提交 */
        if (lba != EMMC_WRITE_TEST_LBA || (count != 1 && count != 4) ||
            count != staged) return rock_csw();
        const volatile uint8_t *src = (const volatile uint8_t *)READ_BUF_ADDR;
        if (loader_crc32(src, count * 512u) != expected) return rock_csw();
        barrier();
        if (emmc_probe_write_test(lba, count)) {
            storage_ready = 0;
            return rock_csw(); /* 失败状态，不自动重写 */
        }
        S.csw_status = 0;
        return rock_csw();
    }
    return 0;
}
#endif

static int rock_cbw(unsigned actual) {
    volatile const unsigned char *p = (volatile const unsigned char *)BULK_OUT;
    struct usb_bot_cbw cbw;
    if (!usb_bot_decode_cbw(p, actual, &cbw)) {
        val("invalid cbw len ", actual);
        return 0;
    }
    S.tag = cbw.tag;
    S.residue = cbw.transfer_bytes;
    S.csw_status = 1;
    unsigned op = cbw.opcode;
#if EMMC_WL_TUNED_VERIFY
    if (op != 0x15) emmc_write_policy_invalidate();
#endif
    S.opcode = op;
#if EMMC_ADMA_FAST
    perf_active = 0;
#endif
    /* 上传数据块正常完成时仅报告累计进度；错误仍打印完整信息。 */
    if (op != 0xd1
#if EMMC_ADMA_FAST
        && op != 0x14
#if EMMC_WL_SECTORS
        && op != 0x15
#endif
#endif
    ) {
        debug_val("rockusb op ", op);
        debug_val("rockusb tag ", S.tag);
        debug_val("rockusb length ", S.residue);
    }
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    if (op >= 0xd9 && op <= 0xdb) return write_test_command(p, op);
    write_staged = 0; /* 其他命令使之前暂存失效 */
#endif
    if ((op >= 0xd0 && op <= 0xd8) || op == 0xde) return hot_command(p, op);
#if LOADER_SELF_UPDATE
    if (op == 0xdf) return hot_command(p, op);
#endif
#if LOADER_DISPLAY
    if (op == 0xdd) return hot_command(p, op);
#endif
    if (op == 0 && S.residue == 0 && p[14] == 6 && p[12] == 0x80) {
        S.csw_status = 0;
        return rock_csw();
    }
    if (op == 0xaa && S.residue == 8 && p[14] == 6 && p[12] == 0x80) {
        volatile unsigned char *out = rock_in();
        for (unsigned i = 0; i < 8; ++i) out[i] = 0;
        S.residue = 0;
        S.csw_status = 0;
        S.bulk_phase = 2;
        S.in_len = 8;
        return bulk_xfer(3, 8);
    }
#if EMMC_ERASE_TEST
    /* 0xdc 私有只读能力查询，供主机测试确认范围和 CID。
     * 不使用整盘 ef，不支持自动扩大擦除范围。 */
    if (op == 0xdc && p[14] == 16 && p[12] == 0x80 && S.residue == 32) {
        const struct rk3588_mmc_card *ec = emmc_probe_card();
        unsigned group = emmc_probe_erase_group();
        /* 即使不可擦除，也完整返回查询数据，不终止 USB。count=0
         * 表示禁止操作；不把未知组或不可对齐组暴露成有效范围。 */
        unsigned allowed = storage_ready && ec &&
            emmc_erase_window_ok(EMMC_ERASE_TEST_LBA, ec->sectors, group,
                                 EMMC_ERASE_TEST_LBA, group);
        volatile unsigned char *out = rock_in();
        put_le(out, 0x31524545u);
        put_le(out + 4, EMMC_ERASE_TEST_LBA);
        put_le(out + 8, allowed ? group : 0);
        put_le(out + 12, ec ? ec->sectors : 0);
        for (unsigned n = 0; n < 4; ++n) put_le(out + 16 + 4*n, ec ? ec->cid[n] : 0);
        return rock_data(32);
    }
    if (op == 0x25) {
        uint32_t lba = ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) |
                       ((uint32_t)p[19] << 8) | p[20];
        unsigned count = ((unsigned)p[22] << 8) | p[23];
        const struct rk3588_mmc_card *ec = emmc_probe_card();
        if (S.residue) return 0;
        if (!storage_ready || !ec || !hot_cpu_ok() || !read_guards() ||
            p[12] != 0 || p[14] != 10 || p[16] || p[21] || p[24] ||
            !emmc_erase_window_ok(EMMC_ERASE_TEST_LBA, ec->sectors,
                                 emmc_probe_erase_group(), lba, count)) {
            msg("Erase refused: invalid window or protocol\n");
            return rock_csw();
        }
        if (emmc_probe_erase_lba(lba, count)) {
            storage_ready = 0;
            msg("Erase failed; storage disabled\n");
            return rock_csw();
        }
        S.csw_status = 0;
        return rock_csw();
    }
#endif
#if EMMC_WL_SECTORS
    if (op == 0x15) {
        const struct rk3588_mmc_card *card = emmc_probe_card();
        uint32_t lba = ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) |
                       ((uint32_t)p[19] << 8) | p[20];
        unsigned count = ((unsigned)p[22] << 8) | p[23];
        if (!storage_ready || !card || !hot_cpu_ok() || !read_guards() ||
            p[12] != 0 || p[14] != 10 || p[16] != 0 || p[21] || p[24] ||
            S.residue != count * 512u ||
            !emmc_write_window_ok(EMMC_WRITE_TEST_LBA, EMMC_WL_SECTORS,
                                  card->sectors, lba, count)) {
            val("wl refused lba ", lba);
            val("wl refused count ", count);
            return 0;
        }
        wl_lba = lba;
        wl_count = count;
        wl_begin = ticks();
        wl_perf_bytes = count * 512u;
        wl_perf_pending = 0;
        S.bulk_phase = 7;
        return wl_out(count * 512u);
    }
#endif
    if (storage_ready && p[12] == 0x80) {
        const struct rk3588_mmc_card *card = emmc_probe_card();
        if (!card) return 0;
        /* rkdeveloptool GetFlashInfo 需要 5B Flash ID；EMMC 为协议类型标记。 */
        if (op == 0x01 && S.residue == 5 && p[14] == 6 && p[16] == 0) {
            volatile unsigned char *out = rock_in();
            out[0] = 'E'; out[1] = 'M'; out[2] = 'M'; out[3] = 'C'; out[4] = 0;
            return rock_data(5);
        }
        if (op == 0x1a && S.residue == 11 && p[14] == 6 && p[16] == 0) {
            volatile unsigned char *out = rock_in();
            for (unsigned i = 0; i < 11; ++i) out[i] = 0;
            put_le(out, card->sectors);
            /* EXT_CSD HC_ERASE_GRP_SIZE, 512 KiB units; 未知时不猜测。 */
            unsigned group = (unsigned)card->ext_csd[224] * 1024u;
            if ((card->ext_csd[175] & 1u) && group <= 65535u) {
                out[4] = (unsigned char)group;
                out[5] = (unsigned char)(group >> 8);
            }
            out[6] = 1; /* 512B logical sector, not NAND physical page */
            out[9] = 0xff; /* manufacturer mapping unknown */
            out[10] = 1; /* one device */
            return rock_data(11);
        }
        if (op == 0x14 && p[14] == 10 && p[16] <= 1 && p[21] == 0) {
            uint32_t lba = ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) |
                           ((uint32_t)p[19] << 8) | p[20];
            unsigned count = ((unsigned)p[22] << 8) | p[23];
            if (!count || count > READ_MAX_SECTORS || S.residue != count * 512u ||
                lba >= card->sectors || count > card->sectors - lba ||
                !read_guards()) {
                msg("read request bounds fail\n");
                return 0;
            }
#if EMMC_ADMA_FAST
            perf_begin = ticks();
            perf_bytes = count * 512u;
            perf_dma = 0;
            perf_active = 1;
#else
            val("read lba ", lba);
            val("read sectors ", count);
#endif
            /* 先完成整个读请求，再一次提交 USB IN；失败不发送部分数据。 */
#if EMMC_MULTI_READ
            if (count > 1) {
                if (emmc_probe_read_blocks(lba, count, READ_BUF)) {
                    storage_ready = 0;
                    val("emmc failed lba ", lba);
                    val("emmc failed sectors ", count);
                    msg("emmc cmd18 failed; power cycle\n");
                    return 0;
                }
            } else
#endif
            {
                for (unsigned n = 0; n < count; ++n) {
                    uint8_t *dst = count == 1 ? sector_data : READ_BUF + n * 512u;
                    if (emmc_probe_read_lba(lba + n, dst)) {
                        storage_ready = 0;
                        val("emmc failed lba ", lba + n);
                        msg("emmc read failed; power cycle\n");
                        return 0;
                    }
                }
            }
            if (count == 1)
                for (unsigned n = 0; n < 512; ++n) rock_in()[n] = sector_data[n];
            barrier();
            if (!read_guards()) { msg("read buffer guard fail\n"); return 0; }
#if EMMC_ADMA_FAST
            if (count > 1) perf_dma = emmc_probe_dma_ticks();
            perf_data = ticks();
#else
            msg("emmc read pass\n");
#endif
            return rock_data(count * 512u);
        }
    }
    /* Unknown command: never touch storage. Report the actual CBW
     * unconditionally, even with info logging. For data IN, finish
     * with a short (zero-length) data packet and a failed CSW with
     * the original full residue; do not present CSW as data.
     * Unsupported data OUT still fails closed: no payload is accepted. */
    msg("rockusb unsupported; no storage access\n");
    val("unsupported opcode ",op);
    val("unsupported direction ",p[12]);
    val("unsupported length ",S.residue);
    val("unsupported CDB length ",p[14]);
    for (unsigned i=0;i<p[14];++i)
        val("unsupported CDB byte ",((uint32_t)i<<8)|p[15+i]);
    if (!S.residue) return rock_csw();
    if (p[12]==0x80) {
        S.bulk_phase=2;
        S.in_len=0;
        msg("rockusb rejected IN; ZLP then failed CSW\n");
        return bulk_xfer(3,0);
    }
    msg("rockusb rejected OUT; halt for safety\n");
    return 0;
}
static int bulk_event(unsigned ep, unsigned type, unsigned st, uint32_t e) {
    if (!S.bulk_phase || !config4) return 0;
    if (type != 1) return 1;
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    barrier();
    unsigned remain = trb[2] & 0xffffffu;
    if ((st & 1) || (trb[3] & 1) || !bulk_guards() || !read_guards() || !hot_guards()) {
        val("rockusb fail event ", e);
        val("rockusb trb size ", trb[2]);
        val("rockusb trb ctrl ", trb[3]);
        return 0;
    }
    if (ep == 2) bulk_out_resource=0;
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    if (ep == 2 && S.bulk_phase == 6) {
        if (remain || !hot_cpu_ok() || write_offset != write_staged || write_offset >= 4) return 0;
        volatile uint8_t *dst = (volatile uint8_t *)READ_BUF_ADDR + 512u * write_offset;
        const volatile uint8_t *src = (const volatile uint8_t *)BULK_OUT;
        for (unsigned n = 0; n < 512; ++n) dst[n] = src[n];
        barrier();
        if (!read_guards()) return 0;
        ++write_staged;
        S.residue = 0;
        S.csw_status = 0;
        return rock_csw();
    }
#endif
#if EMMC_WL_SECTORS
    if (ep == 2 && S.bulk_phase == 7) {
        if (remain || S.opcode != 0x15 || !hot_cpu_ok() ||
            S.residue != wl_count * 512u) return 0;
        /* USB OUT 已完成，eMMC 独占缓冲直至写入和读回完成。 */
        wl_payload_done = ticks();
        unsigned count = wl_count;
        wl_count = 0;
        S.residue = 0;
        if (emmc_probe_write_lba(wl_lba, count)) {
            storage_ready = 0;
            val("wl failed lba ", wl_lba);
            val("wl failed count ", count);
            return rock_csw();
        }
        if (!read_guards()) return 0;
        wl_storage_done = ticks();
        wl_perf_pending = 1;
        S.csw_status = 0;
        return rock_csw();
    }
#endif
    if (ep == 2 && S.bulk_phase == 4) {
        if (remain || hot_state != 1 || hot_done > hot_size ||
            HOT_CHUNK > hot_size - hot_done || !hot_cpu_ok()) return 0;
        volatile uint8_t *dst = (volatile uint8_t *)HOT_BASE + hot_done;
        const volatile uint8_t *src = (const volatile uint8_t *)BULK_OUT;
        for (unsigned i = 0; i < HOT_CHUNK; ++i) dst[i] = src[i];
        barrier();
        if (!hot_guards()) return 0;
        hot_done += HOT_CHUNK;
        if (hot_done == hot_size || !(hot_done % 4096u))
            debug_val("hot received bytes ", hot_done);
        S.residue = 0;
        S.csw_status = 0;
        return rock_csw();
    }
    if (ep == 2 && S.bulk_phase == 1 && remain <= BULK_LEN)
        return rock_cbw(BULK_LEN - remain);
    if (ep == 3 && !remain) {
        if (S.bulk_phase == 2) {
#if EMMC_ADMA_FAST
            if (perf_active && S.opcode == 0x14) perf_csw = ticks();
#endif
            return rock_csw();
        }
        if (S.bulk_phase == 3) {
            ++S.rounds;
#if EMMC_WL_SECTORS
            if (wl_perf_pending && S.opcode == 0x15 && !S.csw_status) {
                uint64_t end = ticks();
                const struct emmc_write_timing *w = emmc_probe_write_timing();
                if (!write_perf.requests) write_perf.first = wl_begin;
                write_perf.last = end;
                ++write_perf.requests;
                write_perf.bytes += wl_perf_bytes;
                write_perf.usb_out += wl_payload_done - wl_begin;
                write_perf.prepare += w->prepare;
                write_perf.policy += w->policy;
                if (w->policy_cached) write_perf.cached_policy += w->policy;
                else write_perf.fresh_policy += w->policy;
                write_perf.ext_prepare += w->ext_prepare;
                write_perf.ext_dma += w->ext_dma;
                write_perf.ext_compare += w->ext_compare;
                write_perf.policy_status += w->policy_status;
                write_perf.policy_cmd23 += w->policy_cmd23;
                write_perf.timing_reset += w->timing_reset;
                if (w->policy > write_perf.max_policy) write_perf.max_policy = w->policy;
                write_perf.descriptor += w->descriptor;
                write_perf.program += w->program;
                write_perf.ready += w->ready;
                write_perf.verify += w->verify;
                write_perf.fill += w->fill;
                write_perf.readback += w->readback;
                write_perf.compare += w->compare;
                write_perf.policy_cached += w->policy_cached;
                write_perf.storage += wl_storage_done - wl_payload_done;
                write_perf.csw += end - wl_storage_done;
                write_perf.total += end - wl_begin;
                wl_perf_pending = 0;
            }
#endif
#if EMMC_ADMA_FAST
            if (perf_active && S.opcode == 0x14 && !S.csw_status) {
                uint64_t end = ticks();
                if (!read_perf.requests) read_perf.first = perf_begin;
                read_perf.last = end;
                ++read_perf.requests;
                read_perf.bytes += perf_bytes;
                read_perf.dma += perf_dma;
                read_perf.storage += perf_data - perf_begin;
                read_perf.usb_in += perf_csw - perf_data;
                read_perf.csw += end - perf_csw;
                read_perf.total += end - perf_begin;
                if (perf_dma > read_perf.max_dma) read_perf.max_dma = perf_dma;
                perf_active = 0;
            } else
#endif
            if ((S.opcode != 0xd1
#if EMMC_WL_SECTORS
                && S.opcode != 0x15
#endif
                ) || S.csw_status)
                if (loader_log_verbose || S.csw_status) val("rockusb csw complete ", S.rounds);
            if (reboot_pending==1) {
                reboot_pending=2; /* CSW 已完成，不再接收新命令。 */
                return 0;
            }
            if (hot_jump) {
                hot_jump = 2; /* host has received CSW; no new OUT DMA */
                return 0;
            }
            if (app_pending) { S.bulk_phase = 5; return 1; }
            S.bulk_phase = 1;
            return bulk_xfer(2, BULK_LEN);
        }
    }
    val("rockusb phase fail event ", e);
    return 0;
}

static int arm4(void) {
    phase4 = 1;
    return xfer4(0, setup4, 8, 2);
}

static int status4(unsigned ep) {
    phase4 = 4;
    return xfer4(ep, setup4, 0, three4 ? 4 : 3);
}

static int reject4(void) {
    return cmd4(0, 4, 0, 0, 0) && arm4();
}

static int reply4(const unsigned char *p, unsigned n, unsigned len, unsigned other) {
    if (n > len)
        n = len;
    for (unsigned i = 0; i < n; ++i)
        data4[i] = p[i];
    if (other && n > 1)
        data4[1] = 7;
    phase4 = 2;
    status_ep4 = 0;
    three4 = 1;
    return xfer4(1, data4, n, 5);
}

static int handle4(void) {
    struct usb_setup_packet setup;
    usb_setup_decode(setup4, &setup);
    unsigned bm = setup.bm, req = setup.request, v = setup.value,
             idx = setup.index, len = setup.length;
    ++setups4;
    if (bm == 0xc0 && req == 0x51 && !v && !idx && len && config4) {
        static const unsigned char pong[] = {'D','D','R','U','S','B','V','B'};
        return reply4(pong, sizeof(pong), len, 0);
    }
    if (setups4 <= 16)
        debug_val("setup ", ((uint64_t)bm << 56) | ((uint64_t)req << 48) |
            ((uint64_t)v << 32) | ((uint64_t)idx << 16) | len);
    if (bm == 0x80 && req == 6 && (v >> 8) == 3 && len) {
        struct usb_descriptor_view descriptor;
        if (usb_string_descriptor_lookup(v & 255, idx, &descriptor))
            return reply4(descriptor.data, descriptor.size, len, 0);
    }
    if (bm == 0x80 && req == 6 && (v & 255) == 0 && idx == 0 && len) {
        struct usb_descriptor_view descriptor;
        if (usb_descriptor_lookup(v >> 8, S.speed, &descriptor)) {
            if ((v >> 8) == 0x0f)
                debug_val("bos reply length ", len < descriptor.size ? len : descriptor.size);
            return reply4(descriptor.data, descriptor.size, len, descriptor.other_speed);
        }
    }
    if (bm == 0 && req == 5 && v <= 127 && !idx && !len && !config4) {
        wr(0xc700, (rd(0xc700) & ~(127U << 3)) | (v << 3));
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    if (bm == 0 && req == 9 && v <= 1 && !idx && !len) {
        /* V5 不回收活动 Bulk TRB；解除配置须冷启动。 */
        if (S.bulk_phase && v != config4) return 0;
        config4 = v;
        if (!S.bulk_phase) config_reported = 0;
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    if (bm == 0x80 && req == 8 && !v && !idx && len == 1) {
        unsigned char b = (unsigned char)config4;
        return reply4(&b, 1, len, 0);
    }
    if ((bm == 0x80 || bm == 0x81 || bm == 0x82) && req == 0 && !v && len == 2 &&
        (idx == 0 || (bm == 0x82 && (idx == 0x80 || (config4 && (idx == 1 || idx == 0x81)))))) {
        unsigned char b[2] = {0, 0};
        return reply4(b, 2, len, 0);
    }
    if (bm == 0x81 && req == 10 && !v && !idx && len == 1 && config4) {
        unsigned char b = 0;
        return reply4(&b, 1, len, 0);
    }
    if (bm == 1 && req == 11 && !v && !idx && !len && config4) {
        phase4 = 3;
        status_ep4 = 1;
        three4 = 0;
        return 1;
    }
    ++stalls4;
    if (stalls4 <= 8) debug_val("stall req ", ((uint64_t)bm << 8) | req);
    return reject4();
}

/* Connect Done establishes the negotiated speed. DWC3 gadget drivers
 * modify both control endpoint configurations at this point, without
 * resetting resource allocation or overwriting the live SETUP TRB. */
static int ep0_connect_config(unsigned speed) {
    if (speed>1) return 0;
    for (unsigned ep=0;ep<2;++ep) {
        if (!cmd4(ep,1,(2u<<30)|(64u<<3),
                  (ep<<25)|(1u<<8)|(1u<<10),0)) return 0;
    }
    ++ep0_modify_count;
    debug_val("EP0 connect modify ",ep0_modify_count);
    debug_val("EP0 setup start result ",ep0_start_cmd[0]);
    debug_val("EP0 setup HWO ",trb4[3]&1u);
    return 1;
}
/* 已配置但仅等待下一条 CBW 时，主机复位不能等同于 DMA 故障。
 * 保持 RUN 和 EP0 SETUP 不动，在控制器内结束旧 Bulk OUT，
 * 解除配置并等待新的 SET_ADDRESS / SET_CONFIGURATION。
 * 其他阶段仍失败关闭，尤其不能重放未确认的写盘/自更新。 */
static int usb_idle_recover(void) {
    if (phase4 != 1) return 0;
    if (!S.bulk_phase) return 1;
    if (LOADER_USB_LEGACY || S.bulk_phase != 1 ||
        hot_jump || app_pending || reboot_pending ||
        !bulk_out_resource || !(trb4[3]&1u) || !(OUT_TRB[3]&1u) ||
        (IN_TRB[3]&1u) || !bulk_guards() || !read_guards() || !hot_guards())
        return 0;
    val("USB idle reset: end Bulk OUT resource ",bulk_out_resource);
    /* ENDTRANSFER 无 IOC：等待命令完成及旧 DWC3 DMA 收尾。
     * 参考 Linux DWC3 gadget 的无 IOC 停止路径，至少等待 1 ms。
     * 在确认结束前不得覆盖 TRB 或 DMA 缓冲。 */
    if (!dwc3_ep_end_transfer(&ep_io, LOADER_USB_LEGACY, 2, bulk_out_resource))
        return 0;
    delay(1);
    wr(0xc720,3);
    if ((rd(0xc720)&15u)!=3u) return 0;
    barrier();
    OUT_TRB[3]=0;
    IN_TRB[3]=0;
    barrier();
    if (!bulk_guards() || !read_guards() || !hot_guards()) return 0;
    bulk_out_resource=0;
    S.bulk_phase=0;
    S.tag=S.residue=S.in_len=S.csw_status=S.opcode=0;
    /* 清掉旧主机的暂存授权，不触碰已安装 APP 或 eMMC 内容。 */
    hot_state=hot_size=hot_done=0;
    hot_crc=0;
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    write_staged=write_offset=0;
#endif
#if EMMC_WL_SECTORS
    wl_count=wl_perf_pending=0;
#endif
#if EMMC_ADMA_FAST
    perf_active=0;
#endif
    ++usb_recoveries;
    msg("USB idle recovery PASS; EP0 ready for re-enumeration\n");
    return 1;
}
static int poll_ep(void) {
    unsigned count = rd(CNT) & 0xfffcu;
    if (count > 256) {
        val("event overflow ", count);
        return 0;
    }
    for (unsigned i = 0; i < count / 4; ++i) {
        barrier();
        uint32_t e = ring4[cursor4];
        if (usb_events<16) usb_trace[usb_events]=e;
        if (usb_events!=~0u) ++usb_events;
        if ((e&1u) && usb_device_events!=~0u) ++usb_device_events;
        cursor4 = (cursor4 + 1) & 63;
        wr(CNT, 4);
        int ok = 1;
        if (e & 1) {
            if (e & 0xfe) return 0;
            unsigned type = (e >> 8) & 15;
            if (type == 7) {
                if (usb_sof_events!=~0u) ++usb_sof_events;
            } else if (type == 1) {
#if EMMC_WL_TUNED_VERIFY
                emmc_write_policy_invalidate();
#endif
                ++resets4;
                config_reported = config4 = 0;
                wr(0xc700, rd(0xc700) & ~(127u << 3));
                debug_msg("usb bus reset\n");
                ok=usb_idle_recover();
            } else if (type == 2) {
                ++connects4;
                unsigned speed = rd(DSTS) & 7;
                S.speed = speed;
                debug_val("usb connect speed ", speed);
                ok=LOADER_USB_LEGACY ? speed<=1 : ep0_connect_config(speed);
            } else if (type == 0) {
#if EMMC_WL_TUNED_VERIFY
                emmc_write_policy_invalidate();
#endif
                config_reported = config4 = 0;
                msg("usb disconnect\n");
                ok=usb_idle_recover();
            } else if (type == 9 || type == 11) {
                ok = 0;
            }
        } else {
            unsigned ep = (e >> 1) & 31, type = (e >> 6) & 15, st = (e >> 12) & 15;
            if (ep > 1) {
                /* 已停止的旧 Bulk 端点可能还有排队事件；不可再解释成 CBW。 */
                if (ep <= 3 && !S.bulk_phase && usb_recoveries) continue;
                if (ep > 3 || !bulk_event(ep, type, st, e)) return 0;
                continue;
            }
            if (type == 1) {
                if ((st & 1) || (trb4[3] & 1)) ok = 0;
                else if (phase4 == 1 && ep == 0)
                    ok = !(trb4[2] & 0xffffff) && handle4();
                else if (phase4 == 2 && ep == 1)
                    phase4 = 3;
                else if (phase4 == 4 && ep == status_ep4) {
                    if (config4 && !config_reported) {
                        config_reported = 1;
                        debug_msg("ddr usb ep0 configured pass\n");
                        if (!bulk_start()) return 0;
                    }
                    ok = arm4();
                } else ok = 0;
            } else if (type == 3 && (st & 3) == 2 && phase4 == 3 && ep == status_ep4)
                ok = status4(ep);
        }
        if (!ok) {
            val("ep0 fail event ", e);
            val("phase ", phase4);
            val("trb size ", trb4[2]);
            val("trb ctrl ", trb4[3]);
            return 0;
        }
    }
    return 1;
}
/* Reset output path from Rockchip TF-A RK3588 system_reset_init().
 * PMU1GRF/SGRF and IOC use high-half write masks; CRU_GLB_RST_CON
 * is ordinary R/W. Configure only reset-related fields, not watchdog
 * or thermal reset source enables. No PMIC register writes.
 * On LubanCat-4 schematic TSADC_SHUT connects to nPOR/PMIC RESETB.
 * Board-level result still requires hardware validation. */
static int reset_route(uintptr_t addr, uint32_t mask, uint32_t value) {
    uint32_t before = loader_mmio_read32(addr);
    val("reboot route before ", ((uint64_t)addr << 32) | before);
    loader_mmio_write32(addr, (mask << 16) | (value & mask));
    barrier();
    uint32_t after = loader_mmio_read32(addr);
    val("reboot route after ", ((uint64_t)addr << 32) | after);
    return (after & mask) == (value & mask);
}

static void system_reboot(void) {
    const uintptr_t rst_con = 0xfd7c0c10UL;
    const uint32_t pmu_first = (1u << 3) | (1u << 2);
    uint32_t old = loader_mmio_read32(rst_con);
    val("reboot CRU_GLB_RST_CON before ", old);
    loader_mmio_write32(rst_con, old | pmu_first);
    barrier();
    uint32_t got = loader_mmio_read32(rst_con);
    val("reboot CRU_GLB_RST_CON after ", got);
    if (got != (old | pmu_first) ||
        !reset_route(0xfd58a004UL, 0xffffu, 0xffffu) ||
        !reset_route(0xfd582000UL, 0x0007u, 0x0007u) ||
        !reset_route(0xfd58a01cUL, 0x3000u, 0x3000u) ||
        !reset_route(0xfd582038UL, 0x0020u, 0x0020u) ||
        !reset_route(0xfd5f0000UL, 0x00f0u, 0x0020u)) {
        msg("reboot: reset routing readback failed; use RESET button\n");
        return;
    }
    msg("reboot: first global reset + PMU + reset output\n");
    delay(50);
    barrier();
    loader_mmio_write32(0xfd7c0c08UL, 0xfdb9u);
    barrier();
    delay(1000);
    msg("reboot: reset did not occur; power cycle required\n");
}

void usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    uint64_t hz, pc;
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    extern const unsigned char _start[];
    pc=(uintptr_t)_start;
    raw_text("\r\n=================RK3588 CODE472 LOADER======================\r\n");
    log_line_start = 1;
#ifdef LOADER_BUILD_TAG
    msg("Build tag: " LOADER_BUILD_TAG "\n");
#endif
#if LOADER_IRAM
    val("CODE472 entry ",pc);
#if LOADER_USB_DMA_IRAM
    msg("IRAM resident / USB DMA (eMMC ADMA stays DDR)\n");
    val("USB IRAM event ring ",RING);
    val("USB IRAM EP0 TRB ",USB_DMA_ADDR(0x200u));
    val("USB IRAM large buffer ",USB_LARGE_BUF);
#else
    msg("IRAM resident / DDR USB DMA (shared eMMC buffer)\n");
    val("USB DDR event ring ",RING);
    val("USB DDR EP0 TRB ",USB_DMA_ADDR(0x200u));
    val("USB DDR large buffer ",READ_BUF_ADDR);
#endif
#elif LOADER_DDR_RESIDENT
    val("CODE472 entry ",pc);
    msg("DDR resident / DDR USB DMA\n");
    dec("Image upload capacity: ",HOT_MAX," bytes");
    dec("Persistent boot capacity: ",boot_image_limit()," bytes");
#else
    debug_val("code472 base ", pc);
#endif
    debug_val("cntfrq before ", hz);
    debug_val("gsnpsid ", rd(0xc120));
    /* BootROM 交接后可能清除 CNTFRQ_EL0；先恢复频率，不重置运行中的计数器。 */
    hz = 24000000u;
    __asm__ volatile("msr cntfrq_el0,%0; isb" :: "r"(hz) : "memory");
    __asm__ volatile("mrs %0,cntfrq_el0" : "=r"(hz));
    debug_val("cntfrq after ", hz);
    if (hz != 24000000u) {
        msg("cntfrq write fail\n");
        return;
    }
    uint64_t t = ticks();
    for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {}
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
        for (unsigned i = 0; i < 10000u && ticks() == t; ++i) {}
        if (ticks() == t) {
            msg("timer fail\n");
            return;
        }
    }
    msg("Timer: 24 MHz [OK]\n");
    if (rd(0xc120)==0x5533300au) {
        usb_reg_capture(usb_reg_entry);
        usb_entry_valid=1;
    }
    if (LOADER_USB_LEGACY && usb_entry_valid) {
        msg("USB legacy takeover reference\n");
        if (halt_device()) delay(300);
        if (!reset_device()) {
            msg("legacy reset failed\n");
            goto fail;
        }
    }
    /* UART Shell、存储与应用的初始化不依赖 USB 主机。 */
    storage_ready = emmc_probe_identify() == 0;
    if (storage_ready) storage_ready = emmc_probe_bus8() == 0;
    if (!storage_ready) msg("emmc init or bus width failed\n");
    for (unsigned id = 0; id < DDR_APP_COUNT; ++id)
        app_guard_init(app_base(id), DDR_APP_MAX);
    app_guard_init(APP_STACK_LO, APP_STACK_TOP - APP_STACK_LO);
    barrier();
usb_start:
    usb_service=0;
    usb_events=usb_device_events=usb_sof_events=0;
    usb_probe_pending=0;
    usb_probe_deadline=0;
    ep0_start_cmd[0]=ep0_start_cmd[1]=0;
    ep0_modify_count=0;
    bulk_out_resource=usb_recoveries=0;
    S.config = S.reported = S.bulk_phase = 0;
    if (rd(0xc120) != 0x5533300au) {
        msg("usb id guard fail; UART only\n");
        goto shell_only;
    }
    usb_mmio_ok=1;
    if (LOADER_USB_LEGACY) {
        /* Preserve the verified MaskROM takeover path. */
        delay(300);
        wr(0xc110,(rd(0xc110)&~((3u<<12)|(1u<<11)))|(2u<<12));
        wr(0xc200,rd(0xc200)&~((1u<<6)|(1u<<31)));
        usb_phy_width=(rd(0xc200)&(1u<<3))?16u:8u;
        usb_freeclk=!!(rd(0xc200)&(1u<<30));
        delay(2);
        wr(0xc700,rd(0xc700)&~((127u<<3)|7u|(1u<<22)));
        wr(0xc720,0);
    } else if (!rk3588_usb2_hw_init(&usb_hw_io,usb_phy_width,
                                    usb_freeclk,usb_grf_phystatus)) {
        msg("USB HW init failed\n");
        goto fail;
    }
#if LOADER_USB_MST23
    if (!usb_mst23_policy()) goto fail;
#endif
    debug_val("USB2 UTMI width ",usb_phy_width);
    usb_hw_debug_value("GUSB2PHYCFG awake ",rd(0xc200));
    unsigned pending = rd(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("old count invalid\n");
        goto fail;
    }
    if (pending) wr(CNT, pending);
    if (rd(CNT) & 0xfffcu) {
        msg("old count not zero\n");
        goto fail;
    }
    for (int i = -16; i < 80; ++i) ring[i] = MARK;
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
        ((volatile uint32_t *)(USB_LARGE_BUF-64))[j]=MARK;
        ((volatile uint32_t *)(USB_LARGE_BUF+READ_MAX_SECTORS*512u))[j]=MARK;
#endif
        HOT_PRE[j] = MARK;
        HOT_POST[j] = MARK;
    }
    barrier();
    if (!read_guards() || !hot_guards()) goto fail;
    debug_msg("read buffer guard pass\n");
    debug_msg("hot slot 0x05000000; 64 kib\n");
    if (!cmd4(0, 9, 0, 0, 0)) goto fail;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!cmd4(ep, 1, 64 << 3, (ep << 25) | (1 << 8) | (1 << 10), 0) ||
            !cmd4(ep, 2, 1, 0, 0)) goto fail;
    }
    for (unsigned ep = 2; ep <= 3; ++ep)
        if (!cmd4(ep, 2, 1, 0, 0)) goto fail;
    wr(0xc720, 3);
    if (!arm4()) goto fail;
    debug_val("EP0 initial setup start result ",ep0_start_cmd[0]);
    usb_hw_debug_value("USB TXFIFO0 ",rd(0xc300));
    usb_hw_debug_value("USB RXFIFO0 ",rd(0xc380));
    debug_msg("USB EP0 TRB armed\n");
    usb_reg_capture(usb_reg_armed);
    usb_armed_valid=1;
    wr(DCTL, rd(DCTL) | RUN);
    if (!LOADER_USB_LEGACY && !wait(DSTS,HALT,0,500)) goto fail;
    usb_service=1;
    msg("USB: waiting for host (2207:350b)\n");
    while (poll_ep()) {
        /* Short optional SOF event test. The normal event consumer
         * remains in charge of all DMA and EP0 traffic. */
        if (usb_probe_deadline && ticks()>=usb_probe_deadline) {
            wr(0xc708,usb_probe_saved_mask);
            usb_probe_deadline=0;
            val("USB probe SOF delta ",usb_sof_events-usb_probe_sof);
            val("USB probe all events delta ",usb_events-usb_probe_count);
            val("USB probe frame before ",usb_probe_frames);
            val("USB probe frame after ",(rd(DSTS)>>3)&0x3fffu);
            val("USB probe bus error low ",rd(0xc130));
            val("USB probe bus error high ",rd(0xc134));
        }
        if (usb_probe_pending) {
            usb_probe_pending=0;
            usb_probe_frames=(rd(DSTS)>>3)&0x3fffu;
            usb_probe_count=usb_events;
            usb_probe_sof=usb_sof_events;
            usb_probe_saved_mask=rd(0xc708);
            wr(0xc708,usb_probe_saved_mask|(1u<<7));
            val("USB probe DEVTEN ",rd(0xc708));
            usb_probe_deadline=ticks()+2400000u;
        }
        if (app_pending && S.bulk_phase == 5) {
            unsigned id = app_pending - 1;
            app_pending = 0;
            app_run(id);
            if (!hot_cpu_ok()) goto fail;
            S.bulk_phase = 1;
            if (!bulk_xfer(2, BULK_LEN)) goto fail;
            shell_prompt();
        }
        shell_poll();
        if (reboot_pending==2 || usb_retry) break;
    }
    if (usb_probe_deadline) {
        wr(0xc708,usb_probe_saved_mask);
        usb_probe_deadline=0;
    }
    if (usb_retry) {
        /* Only pre-configuration retries are allowed; stop DMA first. */
        if (!halt_device() && !reset_device()) {
            usb_retry=0;
            goto fail;
        }
        wr(0xc720,0);
        wr(0xc408,0x80000000u);
        wr(0xc400,0);
        wr(0xc404,0);
        usb_phy_width=usb_retry&255u;
        usb_freeclk=!!(usb_retry&256u);
        usb_grf_phystatus=!!(usb_retry&512u);
        usb_retry=0;
        delay(300);
        goto usb_start;
    }
    if (reboot_pending==2) {
        reboot_pending=0;
        delay(50);
        if (!halt_device()) {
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
            __asm__ volatile("dsb sy; ic iallu; dsb sy; isb; mov x0,xzr; mov x1,xzr; br %0" :: "r"(entry) : "x0","x1","memory");
            __builtin_unreachable();
        }
        msg("hot run halt failed; no jump\n");
    }
fail:
#if LOADER_DISPLAY
    if (resident_display_state==1 && hot_cpu_ok()) (void)resident_display_off();
#endif
    if (!halt_device() && !reset_device()) {
        msg("final halt failed; DMA state unsafe; power cycle required\n");
        return;
    }
    msg("final halt pass\n");
    snapshot();
    val("rockusb rounds ", S.rounds);
    wr(0xc720,0);
    wr(0xc408,0x80000000u);
    wr(0xc400,0);
    wr(0xc404,0);
    usb_service=0;
    S.config=S.reported=S.bulk_phase=0;
    hot_state=hot_jump=app_pending=0;
shell_only:
    msg("USB unavailable; UART shell active\n");
    storage_summary();
    while (reboot_pending!=2 && !usb_retry) shell_poll();
    if (usb_retry) {
        usb_phy_width=usb_retry&255u;
        usb_freeclk=!!(usb_retry&256u);
        usb_grf_phystatus=!!(usb_retry&512u);
        usb_retry=0;
        goto usb_start;
    }
    reboot_pending=0;
    system_reboot();
}
