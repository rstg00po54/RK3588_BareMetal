#include "../include/usb_identity.h"
/* Unified SRAM loader: explicit host commands, never automatic OS boot. */
#include <stdint.h>
#include "loader_memory_map.h"
#include "loader_log_stamp.h"
#include "loader_log.h"
#include "rk3588_usb2_hw.h"
#include "loader_flash_image.h"
#include "loader_shell.h"
#include "loader_emmc.h"
extern int loader_flash_prepare(unsigned,const volatile uint8_t *,unsigned);
extern int loader_flash_step(unsigned,const volatile uint8_t *,unsigned,unsigned);
extern void flash_boot_try(void);
#define USB 0xfc000000UL
#define UART 0xfeb50000UL
#define RING 0x02002000UL
#define DCTL 0xc704
#define DSTS 0xc70c
#define CNT 0xc40c
#define RUN (1u << 31)
#define RESET (1u << 30)
#define HALT (1u << 22)
#define MARK 0xa5a5a5a5u
#define LOAD_BASE 0x05000000UL
#define LOAD_MAX LM_DDR_IMAGE_MAX
/* Staging also accepts the one-sector RLB1 header. The raw execution
 * limit remains LOAD_MAX, independently of the packed image length. */
#define STAGE_MAX LF_OS_MAX
_Static_assert(STAGE_MAX >= LF_IDB_MAX, "IDB staging capacity");
_Static_assert(STAGE_MAX <= LM_STAGE_SPAN, "Packed image exceeds DDR staging");
_Static_assert(STAGE_MAX / 512u <= 65535u, "EP0 block count overflow");
#define CHUNK 512u
#define LOAD_BUF ((volatile uint8_t *)LOAD_BASE)
#define OUT_BUF ((volatile unsigned char *)0x02002800UL)
#define PRE_GUARD ((volatile uint32_t *)(LOAD_BASE - 64))
#define POST_GUARD ((volatile uint32_t *)(LOAD_BASE + STAGE_MAX))
static unsigned blocks, received, executing;
static unsigned staged_verified, flash_kind, flash_done, flash_failed;
static void clear_flash(void) {
    staged_verified=flash_kind=flash_done=flash_failed=0;
}
static uint32_t checksum(void) {
    uint32_t crc = ~0u;
    for (unsigned i = 0; i < blocks * CHUNK; ++i) {
        crc ^= LOAD_BUF[i];
        for (unsigned b = 0; b < 8; ++b)
            crc = (crc >> 1) ^ ((0u - (crc & 1u)) & 0xedb88320u);
    }
    return ~crc;
}
static int guards(void) {
    for (unsigned i = 0; i < 16; ++i)
        if (PRE_GUARD[i] != MARK || POST_GUARD[i] != MARK)
            return 0;
    return 1;
}

static inline void barrier(void) {
    __asm__ volatile("dsb sy" ::: "memory");
}
static uint32_t rd(unsigned off) {
    return *(volatile uint32_t *)(USB + off);
}
static void wr(unsigned off, uint32_t v) {
    *(volatile uint32_t *)(USB + off) = v;
    barrier();
}
static uint64_t ticks(void) {
    uint64_t v;
    __asm__ volatile("isb; mrs %0,cntpct_el0" : "=r"(v));
    return v;
}
static void put(char c) {
    for (unsigned i = 0; i < 100000; ++i) {
        if (*(volatile uint32_t *)(UART + 0x14) & 32) {
            *(volatile uint32_t *)UART = (unsigned char)c;
            return;
        }
    }
}
static unsigned log_line_start = 1;
static void msg(const char *s) {
    while (*s) {
        if (log_line_start && *s != '\r' && *s != '\n') {
            loader_log_stamp(put, ticks());
            log_line_start = 0;
        }
        if (*s == '\n') {
            put('\r');
            log_line_start = 1;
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
static void debug_value(const char *s, uint64_t v) {
    if (loader_log_verbose)
        val(s, v);
}
static void hw_log(const char *s) {
    /* Normal hardware step traces are debug-only; warnings still appear. */
    if (loader_log_verbose || !(s[0]=='U' && s[1]=='S' && s[2]=='B' &&
        s[3]==' ' && s[4]=='H' && s[5]=='W' && s[6]==' ' &&
        s[7]>='1' && s[7]<='5' && s[8]=='/'))
        msg(s);
}
static int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i) {
        if ((rd(off) & mask) == want)
            return 1;
        if (ticks() - t >= (uint64_t)ms * 24000)
            break;
    }
    val("TIMEOUT REG ", off);
    val("TIMEOUT VAL ", rd(off));
    return 0;
}
static void delay(unsigned ms) {
    uint64_t t = ticks();
    for (unsigned i = 0; i < 20000000u; ++i)
        if (ticks() - t >= (uint64_t)ms * 24000)
            break;
}
static void snapshot(void) {
    val("DCTL ", rd(DCTL));
    val("DSTS ", rd(DSTS));
    val("GEVNTADRLO ", rd(0xc400));
    val("GEVNTADRHI ", rd(0xc404));
    val("GEVNTSIZ ", rd(0xc408));
    val("GEVNTCOUNT ", rd(CNT));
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

/* 保留 V2 的事件环，独立的固定 DDR TRB、SETUP、DATA 和状态区域。 */
#define ring4 ((volatile uint32_t *)RING)
#define trb4 ((volatile uint32_t *)0x02002200UL)
#define setup4 ((volatile unsigned char *)0x02002240UL)
#define data4 ((volatile unsigned char *)0x02002280UL)
struct epstate {
    unsigned cursor, phase, config, reported, status_ep, three;
    unsigned setups, resets, connects, stalls;
};
#define S (*(volatile struct epstate *)0x02002300UL)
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
static int cmd4(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2) {
    unsigned b = 0xc800 + ep * 16;
    if (!wait(b + 12, 1 << 10, 0, 50))
        return 0;
    wr(b, p2);
    wr(b + 4, p1);
    wr(b + 8, p0);
    wr(b + 12, cmd | (1 << 10));
    if (!wait(b + 12, 1 << 10, 0, 50))
        return 0;
    if (rd(b + 12) & 0xf000) {
        val("EP CMD ERROR ", rd(b + 12));
        return 0;
    }
    return 1;
}

static int xfer4(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type) {
    uint64_t a = (uintptr_t)buf, t = (uintptr_t)trb4;
    trb4[0] = (uint32_t)a;
    trb4[1] = (uint32_t)(a >> 32);
    trb4[2] = len;
    trb4[3] = (type << 4) | (1 << 11) | (1 << 10) | 3;
    __asm__ volatile("dsb sy" ::: "memory");
    return cmd4(ep, 6, (uint32_t)(t >> 32), (uint32_t)t, 0);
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

static const unsigned char dev4[] = {18, 1, 0, 2, 0, 0, 0, 64,
                                     RK_USB_ID_BYTES(RK_USB_DEV_VID),
                                     RK_USB_ID_BYTES(RK_USB_LOADER_PID),
                                     0, 1, 0, 0, 0, 1};
static const unsigned char cfg4[] = {9, 2, 18, 0, 1, 1, 0, 0x80, 50, 9, 4, 0, 0, 0, 0xff, 0, 0, 0};
static const unsigned char qual4[] = {10, 6, 0, 2, 0, 0, 0, 64, 1, 0};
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
    unsigned bm = setup4[0], req = setup4[1], v = setup4[2] | (setup4[3] << 8),
             idx = setup4[4] | (setup4[5] << 8), len = setup4[6] | (setup4[7] << 8);
    ++setups4;
    if (bm == 0xc0 && req == 0x51 && !v && !idx && len && config4) {
        static const unsigned char pong[] = {'D', 'D', 'R', 'U', 'S', 'B', 'N', '2'};
        return reply4(pong, sizeof(pong), len, 0);
    }
    if (bm == 0xc0 && req == 0x58 && !v && !idx && len == 8 && config4) {
        static const unsigned char caps[]={0x55,0x4c,0x46,0x33,
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
          1,0,0,0
#else
          0,0,0,0
#endif
        };
        return reply4(caps,sizeof caps,len,0);
    }
    if (bm == 0x40 && config4 && !executing) {
        /* Fail closed on an interrupted write; reset/power cycle before retry. */
        if (flash_failed) return reject4();
        if (req == 0x59 && idx == LF_CONFIRM && !len && flash_kind &&
            staged_verified && flash_done < blocks && v == flash_done && guards()) {
            if (loader_flash_step(flash_kind,LOAD_BUF,blocks*CHUNK,flash_done)) {
                flash_failed=1;
                msg("FLASH STEP FAILED; stop, do not retry\n");
                return reject4();
            }
            ++flash_done;
            if(flash_done==blocks) {
                msg("FLASH readback PASS; header committed\n");
                clear_flash();
                blocks=received=0;
            }
            phase4=3;status_ep4=1;three4=0;
            return 1;
        }
        if (flash_done) return reject4();
        if (req == 0x56 && !len && blocks && received==blocks && guards() &&
            checksum()==((uint32_t)v|((uint32_t)idx<<16))) {
            staged_verified=1;
            flash_kind=0;
            msg("RAM staging CRC32 PASS (no execute, no write)\n");
            phase4=3;status_ep4=1;three4=0;
            return 1;
        }
        if (req == 0x57 && !idx && !len && staged_verified && guards() &&
            (v==LF_LOADER||v==LF_OS)) {
            flash_kind=0;
            if(loader_flash_prepare(v,LOAD_BUF,blocks*CHUNK)) {
                msg("FLASH preflight FAILED; no writes\n");
                return reject4();
            }
            flash_kind=v;
            msg("FLASH preflight PASS; no writes\n");
            phase4=3;status_ep4=1;three4=0;
            return 1;
        }
        if (req == 0x55 && !v && !idx && !len) {
            clear_flash();
            executing = 2;
            blocks = received = 0;
            phase4 = 3;
            status_ep4 = 1;
            three4 = 0;
            return 1;
        }
        if (req == 0x52 && v && v <= STAGE_MAX / CHUNK && !idx && !len) {
            clear_flash();
            blocks = v;
            received = 0;
            for (unsigned i = 0; i < 16; ++i)
                PRE_GUARD[i] = POST_GUARD[i] = MARK;
            barrier();
            phase4 = 3;
            status_ep4 = 1;
            three4 = 0;
            return 1;
        }
        if (req == 0x53 && blocks && v == received && v < blocks && !idx && len == CHUNK) {
            phase4 = 5;
            status_ep4 = 1;
            three4 = 1;
            return xfer4(0, OUT_BUF, CHUNK, 5);
        }
        if (req == 0x54 && !len && blocks && blocks <= LOAD_MAX / CHUNK &&
            received == blocks && guards() &&
            checksum() == ((uint32_t)v | ((uint32_t)idx << 16)) &&
            *(volatile uint32_t *)LOAD_BASE == 0xd5034fdfu) {
            executing = 1;
            phase4 = 3;
            status_ep4 = 1;
            three4 = 0;
            return 1;
        }
        return reject4();
    }
    if (loader_log_verbose && setups4 <= 16)
        val("SETUP ", ((uint64_t)bm << 56) | ((uint64_t)req << 48) | ((uint64_t)v << 32) |
                          ((uint64_t)idx << 16) | len);
    if (bm == 0x80 && req == 6 && (v & 255) == 0 && idx == 0 && len) {
        switch (v >> 8) {
            case 1:
                return reply4(dev4, sizeof(dev4), len, 0);
            case 2:
                return reply4(cfg4, sizeof(cfg4), len, 0);
            case 6:
                return reply4(qual4, sizeof(qual4), len, 0);
            case 7:
                return reply4(cfg4, sizeof(cfg4), len, 1);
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
        config4 = v;
        config_reported = 0;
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
        (idx == 0 || (bm == 0x82 && idx == 0x80))) {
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
    if (loader_log_verbose && stalls4 <= 8)
        val("STALL REQ ", ((uint64_t)bm << 8) | req);
    return reject4();
}

static int poll_ep(void) {
    unsigned count = rd(CNT) & 0xfffcu;
    if (count > 256) {
        val("EVENT OVERFLOW ", count);
        return 0;
    }
    for (unsigned i = 0; i < count / 4; ++i) {
        barrier();
        uint32_t e = ring4[cursor4];
        cursor4 = (cursor4 + 1) & 63;
        wr(CNT, 4);
        int ok = 1;
        if (e & 1) {
            if (e & 0xfe)
                return 0;
            unsigned type = (e >> 8) & 15;
            if (type == 1) {
                ++resets4;
                config_reported = config4 = 0;
                if(flash_done || flash_failed) { flash_failed=1; flash_kind=0; } else clear_flash();
                blocks = received = executing = 0;
                wr(0xc700, rd(0xc700) & ~(127u << 3));
                msg("\nUSB: bus reset received\n");
                if (phase4 != 1)
                    ok = 0;
            } else if (type == 2) {
                ++connects4;
                unsigned speed = rd(DSTS) & 7;
                if (speed <= 1)
                    msg(speed == 0 ? "USB: High Speed (480 Mbps)\n" : "USB: Full Speed (12 Mbps)\n");
                else
                    val("USB unsupported speed ", speed);
                if (speed > 1)
                    ok = 0;
            } else if (type == 0) {
                config_reported = config4 = 0;
                if(flash_done || flash_failed) { flash_failed=1; flash_kind=0; } else clear_flash();
                blocks = received = executing = 0;
                msg("USB DISCONNECT\n");
                if (phase4 != 1)
                    ok = 0;
            } else if (type == 9 || type == 11) {
                ok = 0;
            }
        } else {
            unsigned ep = (e >> 1) & 31, type = (e >> 6) & 15, st = (e >> 12) & 15;
            if (ep > 1)
                continue;
            if (type == 1) {
                if ((st & 1) || (trb4[3] & 1))
                    ok = 0;
                else if (phase4 == 1 && ep == 0)
                    ok = !(trb4[2] & 0xffffff) && handle4();
                else if (phase4 == 2 && ep == 1)
                    phase4 = 3;
                else if (phase4 == 5 && ep == 0 && !(trb4[2] & 0xffffff) && received < blocks &&
                         guards()) {
                    for (unsigned k = 0; k < CHUNK; ++k)
                        LOAD_BUF[received * CHUNK + k] = OUT_BUF[k];
                    barrier();
                    ++received;
                    phase4 = 3;
                } else if (phase4 == 4 && ep == status_ep4) {
                    if (config4 && !config_reported) {
                        config_reported = 1;
                        msg("USB: configured, Loader ready\n");
                    }
                    if (executing)
                        return 2; /* 状态 IN 完成后才接管。 */
                    ok = arm4();
                } else
                    ok = 0;
            } else if (type == 3 && (st & 3) == 2 && phase4 == 3 && ep == status_ep4)
                ok = status4(ep);
        }
        if (!ok) {
            val("EP0 FAIL EVENT ", e);
            val("PHASE ", phase4);
            val("TRB SIZE ", trb4[2]);
            val("TRB CTRL ", trb4[3]);
            return 0;
        }
    }
    return 1;
}
/* 仅在当前 MaskROM USB 路径验证；停止原 USB DMA 后才进入 CODE472。 */
int direct_usb_quiesce(void) {
    if (rd(0xc120) != 0x5533300au)
        return -1;
    (void)halt_device();
    if (!reset_device())
        return -1;
    wr(0xc720, 0);
    wr(0xc408, 0x80000000u);
    wr(0xc400, 0);
    wr(0xc404, 0);
    barrier();
    return 0;
}
/* Same measured MST23 policy as the resident OS; only after DMA stops. */
static uint32_t soc_read(uintptr_t addr) {
    return *(volatile uint32_t *)addr;
}
static void soc_mask(uintptr_t addr, uint32_t mask, uint32_t value) {
    *(volatile uint32_t *)addr = (mask << 16) | (value & mask);
    barrier();
}
static const struct rk3588_usb2_io loader_usb_io = {
    .read = rd, .write = wr, .soc_read = soc_read, .soc_mask = soc_mask,
    .delay_ms = delay, .halt = halt_device, .device_reset = reset_device,
    .log = hw_log, .value = val, .debug_value = debug_value
};
static int loader_usb_dma_policy(void) {
    static const uintptr_t a[] = {0xfe03009cu, 0xfe03809cu};
    uint32_t old[2];
    if ((rd(DCTL) & RUN) || !(rd(DSTS) & HALT))
        return 0;
    for (unsigned i = 0; i < 2; ++i) {
        old[i] = soc_read(a[i]);
        if (old[i] != 0xffff0000u && old[i] != 0xffffffffu)
            return 0;
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (old[i] != 0xffff0000u)
            *(volatile uint32_t *)a[i] = 0xffff0000u;
        barrier();
        if (soc_read(a[i]) != 0xffff0000u) {
            for (unsigned j = 0; j <= i; ++j)
                *(volatile uint32_t *)a[j] = old[j];
            barrier();
            return 0;
        }
    }
    return 1;
}
/* USB owns staging until completed or explicitly cancelled. UART inspection
 * is harmless; storage commands run only while EP0 is waiting for SETUP. */
static int shell_usb_idle(void) {
    return phase4==1 && !(rd(CNT)&0xfffcu) && !executing;
}
static int shell_service(void) {
    enum loader_shell_action action=loader_shell_poll();
    if(action==LS_NONE)return 1;
    switch(action){
        case LS_HELP:
            msg("help       List commands\n"
                "info       Loader / USB state\n"
                "emmc       Identify eMMC (read-only)\n"
                "boot       Run OS from eMMC (run-emmc)\n"
                "cancel     Discard staged RAM image (never a partial write)\n"
                "version    Loader version\n"
                "log info   Concise logs\n"
                "log debug  Detailed logs\n"
                "log status Show log level\n");
            break;
        case LS_INFO:
            msg("SRAM Loader / USB " RK_USB_LOADER_ID "\n");
#if defined(LOADER_FLASH_WRITE) && LOADER_FLASH_WRITE
            msg("eMMC flash commands: enabled\n");
#else
            msg("eMMC flash commands: read-only\n");
#endif
            val("Raw OS limit (bytes): ",LOAD_MAX);
            val("Packed image staging limit (bytes): ",STAGE_MAX);
            val("OS slot LBA: ",LM_LOADER_SLOT_LBA);
            val("USB configured: ",config4);
            val("Staged blocks: ",blocks);
            val("Received blocks: ",received);
            val("Flash sectors written: ",flash_done);
            if(flash_failed)msg("Flash failed; power cycle before storage access\n");
            break;
        case LS_VERSION:
            msg("Unified SRAM Loader V2 / ULF3 / UART shell v1\n");
            break;
        case LS_LOG_INFO:
            loader_log_verbose = 0;
            msg("Log: info\n");
            break;
        case LS_LOG_DEBUG:
            loader_log_verbose = 1;
            msg("Log: debug\n");
            break;
        case LS_LOG_STATUS:
            msg(loader_log_verbose ? "Log: debug\n" : "Log: info\n");
            break;
        case LS_UNKNOWN:
            msg("Unknown or too long command; type help\n");
            break;
        case LS_CANCEL:
        case LS_EMMC:
        case LS_BOOT:
            if(!shell_usb_idle()||flash_failed||flash_done){
                msg("Refused: USB busy or incomplete flash; do not interrupt writes\n");
                break;
            }
            if(action==LS_CANCEL){
                clear_flash();blocks=received=0;
                msg("RAM staging discarded; no eMMC writes\n");
                break;
            }
            if(blocks){
                msg("RAM staging reserved by USB; finish upload or type cancel first\n");
                break;
            }
            if(action==LS_EMMC){
                if(emmc_probe_identify())msg("eMMC identify failed\n");
                else{
                    const struct rk3588_mmc_card *card=emmc_probe_card();
                    if(card)val("User sectors: ",card->sectors);
                }
                break;
            }
            /* Unlike USB request 0x55, no status stage needs to be armed.
             * The existing SETUP TRB stays armed on a read/CRC failure. */
            msg("Booting OS from eMMC...\n");
            flash_boot_try();
            if(!(rd(DCTL)&RUN))return 0;
            msg("OS boot failed; still in Loader\n");
            break;
        default: break;
    }
    loader_shell_prompt();
    return 1;
}

void direct_usb_main(void) {
    volatile uint32_t *ring = (volatile uint32_t *)RING;
    if (loader_log_verbose) msg("\nself usb handoff v1\n");
    clear_flash();
    blocks = received = executing = 0;
    if (!rk3588_usb2_hw_init(&loader_usb_io, 16, 0, 0)) {
        msg("USB HW init failed\n");
        return;
    }
    if (!loader_usb_dma_policy()) {
        msg("USB DMA policy failed\n");
        return;
    }
    delay(300);
    unsigned pending = rd(CNT) & 0xfffcu;
    if (pending > 256) {
        msg("OLD COUNT INVALID\n");
        return;
    }
    if (pending)
        wr(CNT, pending);
    if (rd(CNT) & 0xfffcu) {
        msg("OLD COUNT NOT ZERO\n");
        return;
    }
    for (int i = -16; i < 80; ++i)
        ring[i] = MARK;
    barrier();
    for (int i = -16; i < 80; ++i) {
        if (ring[i] != MARK) {
            msg("DDR RING CPU TEST FAIL\n");
            return;
        }
    }
    if (loader_log_verbose) msg("DDR RING CPU TEST PASS\n");
    wr(0xc400, RING);
    wr(0xc404, 0);
    wr(0xc408, 0x80000100u);
    wr(0xc708, 7);
    if (rd(0xc400) != RING || rd(0xc404) || (rd(0xc408) & 0xffffu) != 256u) {
        msg("RING REG READBACK FAIL\n");
        return;
    }
    if (loader_log_verbose) msg("DDR RING REG PASS\n");
    /* 在控制器仍停止时初始化 DMA 工作区。 */
    for (unsigned i = 0; i < 0x200 / 4; ++i)
        ((volatile uint32_t *)0x02002200UL)[i] = 0;
    barrier();
    if (!cmd4(0, 9, 0, 0, 0))
        goto fail;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!cmd4(ep, 1, 64 << 3, (ep << 25) | (1 << 8) | (1 << 10), 0) || !cmd4(ep, 2, 1, 0, 0))
            goto fail;
    }
    wr(0xc720, 3);
    if (!arm4())
        goto fail;
    if (loader_log_verbose) msg("DDR EP0 TRB ARMED\n");
    wr(DCTL, rd(DCTL) | RUN);
    msg("USB: waiting for host (" RK_USB_LOADER_ID ")\n");
    loader_shell_start();
    for (;;) {
        int rc = poll_ep();
        if (!rc)
            break;
        if (rc == 2) {
            if (executing == 2) {
                msg("run-emmc request acknowledged\n");
                flash_boot_try();
                executing = 0;
                if (!(rd(DCTL) & RUN) || !arm4())
                    break;
                continue;
            }
            msg("os crc pass; direct enter\n");
            if (!halt_device() || !reset_device() || !guards())
                break;
            __asm__ volatile("dsb sy; ic iallu; dsb sy; isb; mov x0,xzr; mov x1,xzr; br %0" ::"r"((uint64_t)LOAD_BASE)
                             : "x0", "x1", "memory");
            __builtin_unreachable();
        }
        if (!shell_service())
            break;
    }
fail:
    if (!halt_device() && !reset_device())
        msg("FINAL HALT FAILED\n");
    else
        msg("FINAL HALT PASS\n");
    snapshot();
    msg("RAM ONLY; POWER CYCLE REQUIRED\n");
}
