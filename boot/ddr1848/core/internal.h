#ifndef DDR1848_INTERNAL_H
#define DDR1848_INTERNAL_H

/* DDR 内部接口：按原有依赖顺序排列。 */

/* adjust_apply.h */
#ifndef ADJUST_APPLY_H
#define ADJUST_APPLY_H
#include <stdint.h>
typedef struct {
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
    void *ctx;
} adjust_io;
/* Offsets relative to PHY. rank_count 0..2; delta is packed signed magnitude. */
int adjust_apply(const adjust_io *io, unsigned rank_count, unsigned phase, const uint32_t delta[2]);
#endif

/* adjust_full.h */
#ifndef ADJUST_FULL_H
#define ADJUST_FULL_H

typedef struct {
    adjust_io phy;
    unsigned (*enter)(void *);
    void (*leave)(void *, unsigned);
    void (*pulse)(void *);
    void (*delay)(void *, uint32_t);
} adjust_full_io;
/* Output arrays are optional and use halfword indices 2..2*n+1, matching vendor +4 byte prefix.
 * Original return 0 even for rejected samples. Optional reject_mask reports rejected pass/rank.
 * -2 invalid input, -3 finite poll timeout; after timeout do not reuse partial state. */
int adjust_3af4(const adjust_full_io *, unsigned type, unsigned freq, unsigned n, uint32_t t44,
                uint32_t t1ec, uint16_t *out0, uint16_t *out1, unsigned polls,
                uint32_t *reject_mask);
#endif

/* adjust_sample.h */
#ifndef ADJUST_SAMPLE_H
#define ADJUST_SAMPLE_H
#include <stdint.h>
/* A pure subset of 3af4: 3e10..3ea4 validity gate. Rank is zero-based.
 * Phase is the internal pass index (0 or 1), not the API mode. */
int adjust_sample_valid(uint32_t status, uint32_t a, uint32_t b, uint32_t rank, uint32_t phase);
#endif

/* channel.h */
#ifndef RK3588_CHANNEL_H
#define RK3588_CHANNEL_H
#include <stdint.h>
/* Abstract addresses only. Hook receives original helper offset and 6 ABI args.
 * Helpers must implement their effects or return error; no physical backend. */
struct channel_io {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
    int (*helper)(void *, uint32_t, const uint64_t[6]);
};
struct channel_config {
    uint64_t h, r;
    uint64_t b[4], phy[4], cru[4], grf[2], reset;
    uint32_t active[4], row0[4], row1[4], ranks[4], geom14[4], col[4], geom8[4], map[4];
    uint32_t freq, type, mode, bank, h_e8, h_ec, h100, row_byte1;
};
/* LPDDR4/4X mode0/1, bank0. -1 timeout, -2 bad input, -3 helper failure.
 * Only orchestration; caller must provide helper implementations. */
int channel_lp4(const struct channel_io *, struct channel_config *, unsigned polls);
#endif

/* controller.h */
#ifndef DDR_CONTROLLER_V5_H
#define DDR_CONTROLLER_V5_H
#include <stdint.h>
/* Host trace only. P[37], T[171], row[21], out[29] minimum. Returns count; -1 invalid. No physical MMIO. */
struct ctl_write {
    uint32_t offset, value;
};
int ctl_pack_lp4(const uint32_t *p, uint32_t *t, uint32_t h_f0, uint32_t h_f4, uint32_t bank,
                 const uint8_t *row, uint32_t initial_5a4, struct ctl_write *out);
#endif

/* ctl_init.h */
#ifndef CTL_INIT_H
#define CTL_INIT_H

/* Offline trace. seed[] contains initial offset/value pairs; out[64] minimum.
 * type 7/8 only. mode is original fourth argument. No hardware I/O. */
int ctl_init_lp4(const uint32_t *p, uint32_t *t, uint32_t h0, uint32_t h4, uint32_t freq,
                 uint32_t ranks, uint32_t geom_c, uint32_t geom10, uint32_t mode, uint32_t header14,
                 const uint8_t *row, const struct ctl_write *seed, unsigned seeds,
                 struct ctl_write *out);
#endif

/* dfs_transition.h */
#ifndef DFS_TRANSITION_H
#define DFS_TRANSITION_H
#include <stdint.h>
/* 75d8 slice 7a00..8224, LPDDR4/4X. Addresses supplied by caller.
 * cb2c/cb5c implement controller port gating and restoration; commit and mrw
 * are original helper ABIs, with checked negative return. No physical backend. */
typedef struct {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
    int (*helper)(void *, uint32_t, const uint64_t[4], uint32_t *);
} dfs_transition_io;
typedef struct {
    uint64_t ctl, phy, phycru, grf;
    uint32_t ch, bank, selector, pllbank, row_byte1;
} dfs_transition_cfg;
int dfs_transition_lp4(const dfs_transition_io *, const dfs_transition_cfg *, unsigned polls);
/* Same transition with the four helper bodies implemented locally. The input
 * helper is ignored. Bounded polling and checked errors are intentional changes. */
int dfs_transition_direct(const dfs_transition_io *, const dfs_transition_cfg *, unsigned polls);
#endif

/* dfs_prepare.h */
#ifndef DFS_PREPARE_H
#define DFS_PREPARE_H
#include <stdint.h>

/* Memory callbacks cover both SRAM and MMIO; read64 is SRAM-only. Helpers use
 * original argument order. This is an orchestration layer, not a physical backend. */
typedef struct {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    uint64_t (*read64)(void *, uint64_t);
    int (*helper)(void *, uint32_t, const uint64_t[6], uint64_t *);
} dfs_prepare_io;
typedef struct {
    uint64_t h, active_r, work_r, p, t;
} dfs_prepare_mem;
typedef struct {
    uint32_t freq, type, bank, selector, pllbank;
    uint64_t row;
} dfs_prepare_plan;
/* 7610..776c. -2 invalid inputs, -3 helper failure, -4 selector 3 rejected.
 * Original generator return is ignored; this implementation checks helper errors. */
int dfs_prepare_global(const dfs_prepare_io *, const dfs_prepare_mem *, uint32_t freq,
                       uint32_t bank, dfs_prepare_plan *);
/* 7770..79fc, including 7fc0 and 8088. 1 means absent entry. */
int dfs_prepare_channel(const dfs_prepare_io *, const dfs_prepare_mem *, const dfs_prepare_plan *,
                        unsigned slot, dfs_transition_cfg *, uint32_t *saved_phy);
/* Checked integration of parameter preparation + each channel's preparation
 * and direct self-refresh transition. Stage 0 global, 1 channel setup, 2
 * transition, 3 complete; no training or snapshot yet. Failure is terminal. */
typedef struct {
    unsigned stage, slot;
    int error;
} dfs_pretrain_result;
int dfs_switch_pretraining(const dfs_prepare_io *, const dfs_prepare_mem *,
                           void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                           unsigned polls, dfs_prepare_plan *, dfs_pretrain_result *);
#endif

/* dfs_native.h */
#ifndef DFS_NATIVE_H
#define DFS_NATIVE_H

/* Original-address SRAM and MMIO backend. Header points to a mapped copy
 * of original table at 115d0. Caller owns remaining unresolved helpers. */
typedef struct {
    const dfs_prepare_io *base;
    void (*delay)(void *, uint32_t);
    uint64_t header;
    uint32_t ref_hz, polls;
    uint32_t last_failed;
} dfs_native;
/* 0 on success; -1 invalid, -2 timeout/algorithm failure, -3 missing helper.
 * Never continue a transition after a failed call. */
int dfs_native_call(dfs_native *, uint32_t, const uint64_t[6], uint64_t *);
int dfs_native_pretraining(dfs_native *, const dfs_prepare_mem *, uint32_t freq, uint32_t bank,
                           dfs_prepare_plan *, dfs_pretrain_result *);
/* Checked high-frequency LP4/4X composition, 1848 MHz only, H+F8=0.
 * Records are caller-owned SRAM; target is invalidated before hardware writes.
 * No rollback. On error after stage 0, require cold restart.
 * stage 0 validation, 1 pretraining (channel field is slot), 2 training,
 * 3 post, 4 snapshot, 5 complete. Not a full original-function reproduction. */
typedef struct {
    unsigned stage, channel;
    int error;
    uint32_t helper;
} dfs_high_result;
int dfs_native_high(dfs_native *, const dfs_prepare_mem *, uint32_t freq, uint32_t bank,
                    uint32_t records[4][532], dfs_high_result *);
/* Cold LP4/4X mode0/1, bank0, 528 or 1848 MHz, H+100=0. */
int channel_native_lp4(dfs_native *, uint64_t h, uint64_t r, unsigned mode);
#endif

/* ddr_record.h */
#ifndef DDR_RECORD_H
#define DDR_RECORD_H

#define DDR_RECORD_SIZE 184u
/* BF80 narrow LP4/4X 4GiB four-channel map. Writes caller-owned record only,
 * plus original per-channel auxiliary register writes when flag=1, dual Rank.
 * Not permission to use reported ranges or publish the vendor ATAG. */
int main_ddr_record_4g(dfs_native *, uint64_t h, uint64_t r, unsigned flag, uint8_t *out,
                       unsigned size);
#endif

/* dfs_dispatch.h */
#ifndef DFS_DISPATCH_H
#define DFS_DISPATCH_H
#include <stdint.h>
typedef int (*dfs_train_cb)(void *ctx, uint64_t h, uint32_t ch, uint32_t rank, uint64_t r,
                            uint32_t bank, uint32_t slot, uint32_t mask, uint32_t arg7,
                            uint32_t arg8);
typedef int (*dfs_finalize_cb)(void *ctx, uint64_t r);
/* Original scheduling slice 8254..83f4. Callbacks must implement the original ABI.
 * Returns 0 after scheduling, not a PHY training success indication. */
int dfs_schedule(void *ctx, dfs_train_cb train, dfs_finalize_cb finalize, uint64_t h, uint64_t r,
                 const uint32_t active[4], const uint32_t ranks[4], uint32_t bank, uint32_t slot,
                 uint32_t flag_f8);
#endif

/* dfs_snapshot.h */
#ifndef DFS_SNAPSHOT_H
#define DFS_SNAPSHOT_H
#include <stdint.h>
#include <stddef.h>
typedef uint32_t (*dfs_read)(void *, uint64_t);
typedef void (*dfs_write)(void *, uint64_t, uint32_t);
typedef struct {
    dfs_read read;
    dfs_write write;
    void *ctx;
} dfs_io;
/* A single 0x850-byte frequency record. Rank count limited to 0..2. */
int dfs_phy_snapshot(const dfs_io *io, uint64_t phy, uint32_t ch, uint32_t ranks, uint32_t *record);
int dfs_finish_geometry(uint32_t *record, const uint32_t *geometry, const uint32_t active[4]);
/* 8574..8710, clock snapshot and 11 PHY register tuples; reference clock supplied in Hz. */
int dfs_clock_snapshot(const dfs_io *io, uint64_t phy, uint64_t pll, uint64_t cru, uint32_t ref_hz,
                       uint32_t ranks0, uint32_t *record);
#endif

/* dfs_finish.h */
#ifndef DFS_FINISH_H
#define DFS_FINISH_H

/* 8714..8814. All four 0x850-byte records must be writable, even
 * when saving only bank zero. work is the 0x358-byte DFS working R.
 * Uses physical channel ID, not active-list slot. */
int dfs_save_training_tail(const dfs_io *, const uint64_t phy[4], const uint32_t active[4],
                           const uint32_t work[214], unsigned bank, uint32_t records[4][532]);
/* Compose 8574..88c8, original snapshot stages. Does not execute the
 * preceding post-training hardware cleanup. Call only after that succeeds. */
int dfs_finalize_record(const dfs_io *, const uint64_t phy[4], uint64_t pll0, uint64_t cru,
                        uint32_t ref_hz, const uint32_t active[4], const uint32_t work[214],
                        unsigned bank, uint32_t records[4][532]);
#endif

/* dfs_post.h */
#ifndef DFS_POST_H
#define DFS_POST_H

/* Native bodies for CCB4, B98C and CD78. H and R are original ABI objects.
 * Timeout stops in partial hardware state; caller must not proceed. */
int dfs_state_save(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r, unsigned polls);
int dfs_post_timing(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r, uint32_t *value);
int dfs_state_restore(const dfs_prepare_io *, uint64_t h, unsigned ch, uint64_t r);
/* 83f4..8574 plus 88e0..8964, LP4/4X only. Header is original 115d0.
 * 16c0, 22d4, 3af4 through helper ABI.  CD78/B98C execute directly.
 * Returns on first helper error (intentional checked divergence). */
int dfs_post_channels(const dfs_prepare_io *, const dfs_prepare_mem *, const dfs_prepare_plan *,
                      uint64_t header);
/* Same V23 pretraining API, but CCB4 now executes the recovered state-save
 * body, not the caller hook. Other setup helpers are still externally wired. */
int dfs_switch_pretraining_state(const dfs_prepare_io *, const dfs_prepare_mem *,
                                 void (*delay)(void *, uint32_t), uint32_t freq, uint32_t bank,
                                 unsigned polls, dfs_prepare_plan *, dfs_pretrain_result *);
#endif

/* training_cold.h */
#ifndef TRAINING_COLD_H
#define TRAINING_COLD_H
#include <stdint.h>
/* Abstract per-channel IO, offsets from controller B or PHY. No physical backend. */
struct cold_io {
    void *ctx;
    uint32_t (*read)(void *, unsigned, uint32_t);
    void (*write)(void *, unsigned, uint32_t, uint32_t);
    void (*delay)(void *, uint32_t);
};
enum { COLD_CTL = 0, COLD_PHY = 1 };
/* 528MHz, type7/8, synchronous flag ff, mode=bank=0, scan rank selector 0.
 * -1 empty window, -2 invalid argument, -3 polling timeout, -4 chosen gap
 * if recheck enabled. Any failure after writes requires cold restart. */
int cold_mr12_scan(const struct cold_io *, unsigned polls, unsigned recheck, uint32_t *chosen);
/* Same outer guard, inner mode8 from V10. At 528MHz raw rank selector
 * 1 skips inner training; 3 normalizes to 0. PHY+b8[31:30] must be zero.
 * Not a complete dispatcher. No hardware validation. */
int cold_mode8(const struct cold_io *, unsigned rank, unsigned polls);
#endif

/* training_high_dispatch.h */
#ifndef TRAINING_HIGH_DISPATCH_H
#define TRAINING_HIGH_DISPATCH_H

/* LPDDR4/4X, freq>1065, synchronous ff, scan requested (w7=1),
 * global image+14a04=0. op=8,16,24. R and T frequency equal.
 * rank=0,1,3; mode=0..3; bank=0..3. No actual HW backend. */
int training_high_dispatch(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                           unsigned bank, unsigned op, unsigned polls);
/* Original image+0x14a04 scalar, not interpreted as a physical unit. */
int training_high_dispatch_ex(const struct cold_io *io, unsigned freq, unsigned rank, unsigned mode,
                              unsigned bank, unsigned op, unsigned polls, unsigned scan_requested,
                              uint32_t stored);
struct training_async_state {
    unsigned stage, changed;
};
int training_high_async(const struct cold_io *, unsigned freq, unsigned rank, unsigned mode,
                        unsigned bank, unsigned op, unsigned arg8, unsigned polls,
                        unsigned scan_requested, uint32_t stored, struct training_async_state *);
#endif

/* dfs_training.h */
#ifndef DFS_TRAINING_H
#define DFS_TRAINING_H


/* Four independent I/O contexts; mode and bank refer to original w4/w5 respectively. */
struct dfs_training_channel {
    struct cold_io io;
    unsigned rank_count;
    uint32_t stored;
    struct training_async_state state;
};
struct dfs_training_result {
    unsigned phase, channel;
    int error;
};
/* Checked adapter: stops at first training error, unlike vendor scheduler.
 * No physical backend; requires prior DFS clock/controller preparation. */
int dfs_training_checked(struct dfs_training_channel channels[4], const uint32_t active[4],
                         unsigned freq, unsigned mode, unsigned bank, unsigned polls,
                         struct dfs_training_result *result);
#endif

/* electrical.h */
#ifndef ELECTRICAL_H
#define ELECTRICAL_H
#include <stdint.h>
/* Address spaces are separate. Commit polling is bounded for the offline API. */
struct electrical_io {
    void *ctx;
    uint32_t (*read)(void *, unsigned, uint32_t);
    void (*write)(void *, unsigned, uint32_t, uint32_t);
};
/* space 0=controller, 1=PHY. r: original 0x358-byte structure. */
int electrical_lp4(const struct electrical_io *io, uint32_t r[214], unsigned ch, unsigned bank,
                   unsigned mode, unsigned use_saved);
#endif

/* high_train.h */
#ifndef HIGH_TRAIN_H
#define HIGH_TRAIN_H
#include <stdint.h>
typedef struct {
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
    void *ctx;
} high_io;
/* PHY-relative IO. Return -2 on added poll timeout; vendor polls indefinitely. */
int high_train_1e48(const high_io *, uint32_t freq, uint32_t rank, uint32_t phase,
                    uint32_t max_poll);
#endif

/* main_second.h */
#ifndef MAIN_SECOND_H
#define MAIN_SECOND_H

/* Main cold-init second pass a870..a8c4, a98c..aad0, narrow LP4/4X 1848 MHz, H+100=0.
 * Callback receives the original nine arguments, including stack flag for 41b8.
 * No retry after a hardware error; caller must reset. */
typedef int (*main_helper9)(void *, uint32_t, const uint64_t[9]);
typedef struct {
    const dfs_prepare_io *mem;
    void *ctx;
    main_helper9 call;
    uint64_t header;
} main_second_io;
typedef struct {
    unsigned stage, ch;
    uint32_t helper, freq;
    int error;
} main_second_result;
int main_second_lp4(const main_second_io *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                    main_second_result *);
/* Native parameters, training, adjustment and pulse. Outer channel init 89dc
 * and geometry reporting 6da4 remain explicit external callbacks. */
int main_second_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                       main_helper9 external, void *ctx, main_second_result *);
/* report=NULL deliberately suppresses original channel geometry log (6da4). */
int main_second_cold_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            main_helper9 report, void *ctx, main_second_result *);
#endif

/* main_first.h */
#ifndef MAIN_FIRST_H
#define MAIN_FIRST_H

/* Narrow first pass: caller supplies original H/R/P/T layout and platform data.
 * stage 0 validation, 1 parameter generation, 2 cold channel init, 3 probe,
 * 4 geometry committed. Any failure after hardware writes requires cold reset.
 * Unlike vendor, no channel degradation or retry. */
typedef struct {
    unsigned stage, channel;
    uint32_t helper;
    int error;
} main_first_result;
int main_probe_native(dfs_native *, uint64_t h, uint64_t r, unsigned attempt, main_first_result *);
int main_first_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t, unsigned type,
                      main_first_result *);
typedef struct {
    main_first_result first;
    main_second_result second;
} main_cold_result;
/* No memory mapping, no memory test, no platform setup or final handoff. */
int main_cold_lp4_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                         unsigned type, main_cold_result *);
#endif

/* main_handoff.h */
#ifndef MAIN_HANDOFF_H
#define MAIN_HANDOFF_H

/* Original CE24 final register writes. Checks active slots and fixed RK3588
 * PHY/CRU/GRF bases before changing anything. Does NOT publish DDR readiness. */
int main_final_registers(dfs_native *, uint64_t h);
/* Original 160C copies a 16-byte prefix then header bytes. The last 8 prefix
 * bytes are not initialized by the original function; caller specifies them.
 * This pure builder writes only a caller-owned local buffer, NOT DRAM. */
int main_handoff_record(const uint8_t *header, unsigned len, unsigned type, uint64_t reserved,
                        uint8_t *out, unsigned outlen);
/* 20CC first 40-byte UART payload, before tag publication. */
int main_uart_record(uint32_t config, uint8_t *out, unsigned outlen);
/* CF38 writes physical register addresses into caller-owned H SRAM. Does not clear other H fields. */
int main_platform_descriptor(dfs_native *, uint64_t h);
/* CED0 global handshake. Bounded poll; failure requires cold reset. */
int main_platform_handshake(dfs_native *, uint64_t h);
#endif

/* main_map.h */
#ifndef MAIN_MAP_H
#define MAIN_MAP_H

/* Narrow v1.18 LP4/4X four-channel 4 GiB path, canonical H slots. This is
 * geometry-derived capacity, NOT measured memory or a usable physical range.
 * No final vendor handoff, no DRAM test. Any error after init requires reset. */
typedef struct {
    unsigned stage;
    int error;
    uint64_t capacity;
    uint32_t selector;
} main_map_result;
typedef struct {
    main_cold_result cold;
    main_map_result map;
} main_mapped_result;
int main_map_lp4_native(dfs_native *, uint64_t h, uint64_t r, main_map_result *);
int main_cold_mapped_native(dfs_native *, uint64_t h, uint64_t r, uint64_t p, uint64_t t,
                            unsigned type, main_mapped_result *);
#endif

/* map.h */
#ifndef DDR_MAP_H
#define DDR_MAP_H
#include <stdint.h>
typedef struct {
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void *ctx;
} map_io;
typedef struct {
    uint32_t g[4][27];
    uint32_t active[4], type, selector, table[7];
    uint64_t grf0, grf1, grf2;
} map_input;
uint64_t rank_capacity(const uint32_t *g, uint32_t rank, uint32_t type);
int channel_map(const map_io *io, const map_input *p);
#endif

/* params.h */
#ifndef RK3588_PARAMS_H
#define RK3588_PARAMS_H
#include <stdint.h>
/* R[214], P[37], T[171], separate buffers, type 7/8 only. */
int params_lp4(uint32_t *r, uint32_t *p, uint32_t *t, unsigned freq, unsigned type,
               unsigned preserve);
#endif

/* phy_lp4.h */
#ifndef PHY_LP4_H
#define PHY_LP4_H
#include <stdint.h>
/* Offline interface: register offsets, no physical backend supplied. */
struct phy_io {
    void *ctx;
    uint32_t (*read_phy)(void *, uint32_t);
    void (*write_phy)(void *, uint32_t, uint32_t);
    uint32_t (*read_ctl)(void *, uint32_t);
};
int phy_lp4(const struct phy_io *io, const uint32_t p[37], const uint32_t t[171],
            const uint8_t row[21], unsigned ranks, unsigned row0, unsigned row1, unsigned mode,
            unsigned bank, unsigned flag);
#endif

/* pll.h */
#ifndef DDR_PLL18_H
#define DDR_PLL18_H
#include <stdint.h>
typedef struct {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    void (*delay)(void *, uint32_t);
} pll_io;
/* Adapted 17bc interface: absolute MMIO addresses, reference clock Hz, target MHz, bank 0/1, raw header word. */
int pll_program(const pll_io *, uint64_t phycru, uint64_t cru, uint32_t ref_hz, uint32_t target,
                uint32_t bank, uint32_t header, uint32_t guard);
#endif

/* probe.h */
#ifndef PROBE_H
#define PROBE_H
#include <stdint.h>
/* First probe, LPDDR4/4X, <=532 MHz. No direct hardware access. */
struct probe_io {
    void *ctx;
    uint32_t (*read)(void *, uint64_t);
    void (*write)(void *, uint64_t, uint32_t);
    int (*train)(void *, unsigned, unsigned);
    uint32_t (*mrr)(void *, unsigned, unsigned, unsigned);
    void (*mrw)(void *, unsigned, unsigned, unsigned, unsigned);
    void (*pulse)(void *, unsigned);
};
struct probe_state {
    uint64_t b[4], phy[4];
    uint32_t active[4], g[4][27], type, freq, attempt;
};
int probe_lp4(const struct probe_io *, struct probe_state *);
int probe_lp4_checked(const struct probe_io *, struct probe_state *, int (*status)(void *));
#endif

/* sram_boot.h */
#ifndef SRAM_BOOT_H
#define SRAM_BOOT_H


/* Caller-owned non-overlapping workspace, not the vendor's fixed addresses. */
#define SRAM_WORK_SIZE 0x3c00u
#define SRAM_H_OFF 0x3440u
#define SRAM_R_OFF 0x3550u
#define SRAM_P_OFF 0x38b0u
#define SRAM_T_OFF 0x3950u
int sram_workspace_prepare(dfs_native *, uint64_t workspace, unsigned size);
int sram_workspace_preflight(dfs_native *, uint64_t workspace, unsigned type);
/* ONLY for model/test backends until the original main's omitted steps are resolved. */
int sram_model_cold(dfs_native *, uint64_t workspace, unsigned size, unsigned type,
                    main_mapped_result *);
#endif

/* switch.h */
#ifndef DDR_SWITCH18_H
#define DDR_SWITCH18_H

/* 2944 wrapper, explicit addresses instead of vendor descriptor. No target backend. */
int dfi_pll_switch(const pll_io *, uint64_t ctl, uint64_t phycru, uint64_t cru, uint64_t grf,
                   uint32_t channel, uint32_t typ, uint32_t bank, uint32_t hz, uint32_t rate,
                   uint32_t header, uint32_t poll_limit, uint32_t guard);
#endif

/* timing.h */
#ifndef RK3588_DDR_TIMING_V3_H
#define RK3588_DDR_TIMING_V3_H
#include <stdint.h>
/* At least 37 P words, 171 T words; nonoverlapping, native little endian. */
int timing_lp4(const uint32_t *p, uint32_t *t, uint32_t type, uint32_t override);
void timing_set_override(uint32_t value);
/* Only LPDDR4/4X types 7/8 are reconstructed. */
int timing_dispatch(const uint32_t *p, uint32_t *t);
#endif

/* training_math.h */
#ifndef TRAINING_MATH_H
#define TRAINING_MATH_H
#include <stdint.h>
struct training_io {
    void *ctx;
    uint32_t (*read)(void *, uint32_t);
    void (*write)(void *, uint32_t, uint32_t);
};
/* Original window choice. Return -1 for empty window. Mask bit d represents delta d. */
int training_select(uint32_t base, uint32_t pass_mask);
/* Original ten-word transformation, with AArch64 UDIV-by-zero semantics. */
void training_pack_raw(const struct training_io *, const uint32_t raw[10], uint32_t period);
/* Optional validation for physical use; not part of vendor arithmetic. */
int training_validate(const uint32_t raw[10], uint32_t period);
uint32_t training_period(uint32_t b0, uint32_t b4);
#endif

/* training_mode8.h */
#ifndef TRAINING_MODE8_H
#define TRAINING_MODE8_H

/* Only the inner 528MHz path: caller must perform original outer guard and preparation.
 * rank_index is the raw selector in original w21, not a physical rank count.
 * 0/1 select individual rank bits; 3 selects both. No real hardware validation. */
int training_mode8_inner(const struct training_io *, void (*delay_us)(void *, uint32_t),
                         unsigned rank_index, unsigned polls);
int training_mode8_after_dispatch(const struct training_io *, void (*delay_us)(void *, uint32_t),
                                  unsigned rank_index, unsigned polls);
#endif

#endif /* DDR1848_INTERNAL_H */
