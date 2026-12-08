#ifndef ROCKUSB_INTERNAL_H
#define ROCKUSB_INTERNAL_H
#include <stdint.h>
#include "rk3588_usb2_hw.h"
#include "codec.h"
#include "dwc3_ep.h"
#include "rk3588_dwc3.h"
#define USB 0xfc000000UL
#ifndef LOADER_USB_LEGACY
#define LOADER_USB_LEGACY 0
#endif
#include "loader_platform.h"
#include "arch/arm64/cpu.h"
#include "log/log.h"
#include "kernel/system.h"
#include "kernel/message.h"
#include "rockusb/service.h"
#include "kernel/app_manager.h"
#include "shell/shell.h"
#if LOADER_DDR_RESIDENT
#include "fs/fat32_service.h"
#endif
#define raw_text shell_raw_text
/* RockUSB 内部日志别名，不属于公共接口。 */
#define put os_log_put
#define msg os_log_msg
#define val os_log_val
#define number os_log_number
#define dec os_log_dec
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

/* 独立 64 KiB DDR 读缓冲；与低地址事件环、0x03001000 主体和栈不重叠。 */
#define READ_MAX_SECTORS LOADER_READ_MAX_SECTORS
#define READ_BUF_ADDR LOADER_READ_BUF_ADDR
#define READ_BUF ((uint8_t *)READ_BUF_ADDR)
#define READ_PRE ((volatile uint32_t *)(READ_BUF_ADDR - 64))
#define READ_POST ((volatile uint32_t *)(READ_BUF_ADDR + READ_MAX_SECTORS * 512u))
/* 仅允许可信物理 USB 调试连接。沿用 SRAM 上传的顺序写入、
 * CRC32 校验、显式执行语义，不开放任意地址写入或 Flash 写入。 */
#define HOT_BASE LM_STAGE_BASE
#define HOT_MAX LM_LOADER_IMAGE_MAX
#define HOT_CHUNK 512u
#define HOT_PRE ((volatile uint32_t *)(HOT_BASE - 64))
#define HOT_POST ((volatile uint32_t *)(HOT_BASE + HOT_MAX))

/* 保留 V2 的事件环，独立的固定 DDR TRB、SETUP、DATA 和状态区域。 */
#define event_ring ((volatile uint32_t *)RING)
#define ep0_trb ((volatile uint32_t *)USB_DMA_ADDR(0x200u))
#define ep0_setup_buffer ((volatile unsigned char *)USB_DMA_ADDR(0x240u))
#define ep0_data_buffer ((volatile unsigned char *)USB_DMA_ADDR(0x280u))
/* Values match the existing EP0 state machine and DMA state layout. */
enum ep0_phase {
    EP0_IDLE = 0,
    EP0_SETUP = 1,
    EP0_DATA = 2,
    EP0_WAIT_STATUS = 3,
    EP0_STATUS = 4
};
struct epstate {
    unsigned cursor, phase, config, reported, status_ep, three;
    unsigned setups, resets, connects, stalls;
    unsigned speed, bulk_phase, rounds;
    uint32_t tag, residue;
    unsigned in_len, csw_status, opcode;
};
#define S (*(volatile struct epstate *)USB_DMA_ADDR(0x300u))
#define event_cursor S.cursor
#define ep0_phase S.phase
#define usb_config S.config
#define config_reported S.reported
#define ep0_status_endpoint S.status_ep
#define ep0_has_data_stage S.three
#define ep0_setup_count S.setups
#define usb_reset_count S.resets
#define usb_connect_count S.connects
#define ep0_stall_count S.stalls
/* EP1 OUT/IN 对应物理端点 2/3；各有独立 TRB 和缓冲区。 */
#define BULK_LEN 512u
#define BULK_OUT ((volatile uint32_t *)USB_DMA_ADDR(0x800u))
#define BULK_IN ((volatile uint32_t *)USB_DMA_ADDR(0xc00u))
#define OUT_TRB ((volatile uint32_t *)USB_DMA_ADDR(0x400u))
#define IN_TRB ((volatile uint32_t *)USB_DMA_ADDR(0x440u))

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
#define USB2_GRF 0xfd5d0000ul
#define get_le usb_bot_get_le32
#define put_le usb_bot_put_le32

struct rockusb_read_stats {
    uint64_t requests, bytes, dma, storage, usb_in, csw, total;
    uint64_t first, last, max_dma;
};
struct rockusb_write_stats {
    uint64_t requests, bytes, usb_out, prepare, program, ready, verify, storage, csw, total, first,
        last;
    uint64_t fill, readback, compare, policy_cached, policy, descriptor;
    uint64_t fresh_policy, cached_policy, ext_prepare, ext_dma, ext_compare;
    uint64_t policy_status, policy_cmd23, timing_reset, max_policy;
};

/* State owned by RockUSB; all accesses remain single-core. */
#if EMMC_WL_SECTORS
extern uint32_t wl_lba;
extern unsigned wl_count;
extern uint64_t wl_begin, wl_payload_done, wl_storage_done;
extern unsigned wl_perf_bytes, wl_perf_pending;
extern struct rockusb_write_stats write_perf;
#endif
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
extern unsigned write_staged, write_offset;
#endif
extern unsigned hot_state, hot_size, hot_done, hot_jump;
extern unsigned reboot_pending, app_pending;
extern unsigned usb_service, usb_mmio_ok;
extern unsigned usb_retry, usb_phy_width, usb_freeclk, usb_grf_phystatus;
extern unsigned usb_events, usb_device_events;
extern unsigned usb_sof_events, usb_probe_pending;
extern unsigned usb_probe_frames, usb_probe_count, usb_probe_sof, usb_probe_saved_mask;
extern uint64_t usb_probe_deadline;
extern uint32_t ep0_start_cmd[2];
extern unsigned ep0_modify_count;
extern unsigned bulk_out_resource, usb_recoveries;
extern uint32_t usb_trace[16];
extern uint32_t hot_crc;

/* USB hardware snapshot and controller access. */
extern uint32_t usb_reg_entry[], usb_reg_armed[];
extern unsigned usb_entry_valid, usb_armed_valid;
extern const struct rk3588_usb2_io usb_hw_io;
int wait(unsigned off, uint32_t mask, uint32_t want, unsigned ms);
void usb_reg_capture(uint32_t *dst);
void usb_reg_compare(void);
#if LOADER_USB_MST23
int usb_mst23_policy(void);
#endif
void usb_dma_firewall(void);
void snapshot(void);
int reset_device(void);
void usb_hw_debug_value(const char *s, uint64_t v);

/* Endpoint and transfer helpers; DMA layout is declared above. */
int endpoint_end_transfer(unsigned ep, unsigned resource);
int endpoint_command(unsigned ep, unsigned cmd, uint32_t p0, uint32_t p1, uint32_t p2);
int ep0_transfer(unsigned ep, volatile unsigned char *buf, unsigned len, unsigned type);
int bulk_guards(void);
int read_guards(void);
int bulk_xfer(unsigned ep, unsigned len);
#if EMMC_WL_SECTORS
int wl_out(unsigned len);
#endif
void storage_summary(void);
int bulk_start(void);
volatile unsigned char *rock_in(void);

/* Read/write performance accounting. */
#if EMMC_ADMA_FAST
extern struct rockusb_read_stats read_perf;
extern uint64_t perf_begin, perf_data, perf_csw, perf_dma;
extern unsigned perf_bytes, perf_active;
#endif

/* Upload validation and BOT responses. */
#if LOADER_DDR_RESIDENT || LOADER_SELF_UPDATE
unsigned boot_image_limit(void);
#endif
int hot_guards(void);
int hot_cpu_ok(void);
uint32_t hot_checksum(void);
int bulk_event(unsigned ep, unsigned type, unsigned st, uint32_t e);
int ep0_receive_setup(void);
int poll_ep(void);

#endif
