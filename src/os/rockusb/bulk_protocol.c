#include "internal.h"

static uint8_t sector_data[512];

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
    if (op != 0x15)
        emmc_write_policy_invalidate();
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
    if (op >= 0xd9 && op <= 0xdb)
        return write_test_command(p, op);
    write_staged = 0; /* 其他命令使之前暂存失效 */
#endif
    if ((op >= 0xd0 && op <= 0xd8) || op == 0xde)
        return hot_command(p, op);
#if LOADER_SELF_UPDATE
    if (op == 0xdf)
        return hot_command(p, op);
#endif
#if LOADER_DISPLAY
    if (op == 0xdd)
        return hot_command(p, op);
#endif
    if (op == 0 && S.residue == 0 && p[14] == 6 && p[12] == 0x80) {
        S.csw_status = 0;
        return rock_csw();
    }
    if (op == 0xaa && S.residue == 8 && p[14] == 6 && p[12] == 0x80) {
        volatile unsigned char *out = rock_in();
        for (unsigned i = 0; i < 8; ++i)
            out[i] = 0;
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
        for (unsigned n = 0; n < 4; ++n)
            put_le(out + 16 + 4 * n, ec ? ec->cid[n] : 0);
        return rock_data(32);
    }
    if (op == 0x25) {
        uint32_t lba =
            ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) | ((uint32_t)p[19] << 8) | p[20];
        unsigned count = ((unsigned)p[22] << 8) | p[23];
        const struct rk3588_mmc_card *ec = emmc_probe_card();
        if (S.residue)
            return 0;
        if (!storage_ready || !ec || !hot_cpu_ok() || !read_guards() || p[12] != 0 || p[14] != 10 ||
            p[16] || p[21] || p[24] ||
            !emmc_erase_user_ok(ec->sectors, emmc_probe_erase_group(), lba, count)) {
            msg("Erase refused: bounds, alignment or protocol\n");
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
        uint32_t lba =
            ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) | ((uint32_t)p[19] << 8) | p[20];
        unsigned count = ((unsigned)p[22] << 8) | p[23];
        if (!storage_ready || !card || !hot_cpu_ok() || !read_guards() || p[12] != 0 ||
            p[14] != 10 || p[16] != 0 || p[21] || p[24] || S.residue != count * 512u ||
            !emmc_write_window_ok(0, card->sectors, card->sectors, lba, count)) {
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
        if (!card)
            return 0;
        /* rkdeveloptool GetFlashInfo 需要 5B Flash ID；EMMC 为协议类型标记。 */
        if (op == 0x01 && S.residue == 5 && p[14] == 6 && p[16] == 0) {
            volatile unsigned char *out = rock_in();
            out[0] = 'E';
            out[1] = 'M';
            out[2] = 'M';
            out[3] = 'C';
            out[4] = 0;
            return rock_data(5);
        }
        if (op == 0x1a && S.residue == 11 && p[14] == 6 && p[16] == 0) {
            volatile unsigned char *out = rock_in();
            for (unsigned i = 0; i < 11; ++i)
                out[i] = 0;
            put_le(out, card->sectors);
            /* EXT_CSD HC_ERASE_GRP_SIZE, 512 KiB units; 未知时不猜测。 */
            unsigned group = (unsigned)card->ext_csd[224] * 1024u;
            if ((card->ext_csd[175] & 1u) && group <= 65535u) {
                out[4] = (unsigned char)group;
                out[5] = (unsigned char)(group >> 8);
            }
            out[6] = 1;    /* 512B logical sector, not NAND physical page */
            out[9] = 0xff; /* manufacturer mapping unknown */
            out[10] = 1;   /* one device */
            return rock_data(11);
        }
        if (op == 0x14 && p[14] == 10 && p[16] <= 1 && p[21] == 0) {
            uint32_t lba =
                ((uint32_t)p[17] << 24) | ((uint32_t)p[18] << 16) | ((uint32_t)p[19] << 8) | p[20];
            unsigned count = ((unsigned)p[22] << 8) | p[23];
            if (!count || count > READ_MAX_SECTORS || S.residue != count * 512u ||
                lba >= card->sectors || count > card->sectors - lba || !read_guards()) {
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
                for (unsigned n = 0; n < 512; ++n)
                    rock_in()[n] = sector_data[n];
            barrier();
            if (!read_guards()) {
                msg("read buffer guard fail\n");
                return 0;
            }
#if EMMC_ADMA_FAST
            if (count > 1)
                perf_dma = emmc_probe_dma_ticks();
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
    val("unsupported opcode ", op);
    val("unsupported direction ", p[12]);
    val("unsupported length ", S.residue);
    val("unsupported CDB length ", p[14]);
    for (unsigned i = 0; i < p[14]; ++i)
        val("unsupported CDB byte ", ((uint32_t)i << 8) | p[15 + i]);
    if (!S.residue)
        return rock_csw();
    if (p[12] == 0x80) {
        S.bulk_phase = 2;
        S.in_len = 0;
        msg("rockusb rejected IN; ZLP then failed CSW\n");
        return bulk_xfer(3, 0);
    }
    msg("rockusb rejected OUT; halt for safety\n");
    return 0;
}
int bulk_event(unsigned ep, unsigned type, unsigned st, uint32_t e) {
    if (!S.bulk_phase || !config4)
        return 0;
    if (type != 1)
        return 1;
    volatile uint32_t *trb = ep == 2 ? OUT_TRB : IN_TRB;
    barrier();
    unsigned remain = trb[2] & 0xffffffu;
    if ((st & 1) || (trb[3] & 1) || !bulk_guards() || !read_guards() || !hot_guards()) {
        val("rockusb fail event ", e);
        val("rockusb trb size ", trb[2]);
        val("rockusb trb ctrl ", trb[3]);
        return 0;
    }
    if (ep == 2)
        bulk_out_resource = 0;
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    if (ep == 2 && S.bulk_phase == 6) {
        if (remain || !hot_cpu_ok() || write_offset != write_staged || write_offset >= 4)
            return 0;
        volatile uint8_t *dst = (volatile uint8_t *)READ_BUF_ADDR + 512u * write_offset;
        const volatile uint8_t *src = (const volatile uint8_t *)BULK_OUT;
        for (unsigned n = 0; n < 512; ++n)
            dst[n] = src[n];
        barrier();
        if (!read_guards())
            return 0;
        ++write_staged;
        S.residue = 0;
        S.csw_status = 0;
        return rock_csw();
    }
#endif
#if EMMC_WL_SECTORS
    if (ep == 2 && S.bulk_phase == 7) {
        if (remain || S.opcode != 0x15 || !hot_cpu_ok() || S.residue != wl_count * 512u)
            return 0;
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
        if (!read_guards())
            return 0;
        wl_storage_done = ticks();
        wl_perf_pending = 1;
        S.csw_status = 0;
        return rock_csw();
    }
#endif
    if (ep == 2 && S.bulk_phase == 4) {
        if (remain || hot_state != 1 || hot_done > hot_size || HOT_CHUNK > hot_size - hot_done ||
            !hot_cpu_ok())
            return 0;
        volatile uint8_t *dst = (volatile uint8_t *)HOT_BASE + hot_done;
        const volatile uint8_t *src = (const volatile uint8_t *)BULK_OUT;
        for (unsigned i = 0; i < HOT_CHUNK; ++i)
            dst[i] = src[i];
        barrier();
        if (!hot_guards())
            return 0;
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
            if (perf_active && S.opcode == 0x14)
                perf_csw = ticks();
#endif
            return rock_csw();
        }
        if (S.bulk_phase == 3) {
            ++S.rounds;
#if EMMC_WL_SECTORS
            if (wl_perf_pending && S.opcode == 0x15 && !S.csw_status) {
                uint64_t end = ticks();
                const struct emmc_write_timing *w = emmc_probe_write_timing();
                if (!write_perf.requests)
                    write_perf.first = wl_begin;
                write_perf.last = end;
                ++write_perf.requests;
                write_perf.bytes += wl_perf_bytes;
                write_perf.usb_out += wl_payload_done - wl_begin;
                write_perf.prepare += w->prepare;
                write_perf.policy += w->policy;
                if (w->policy_cached)
                    write_perf.cached_policy += w->policy;
                else
                    write_perf.fresh_policy += w->policy;
                write_perf.ext_prepare += w->ext_prepare;
                write_perf.ext_dma += w->ext_dma;
                write_perf.ext_compare += w->ext_compare;
                write_perf.policy_status += w->policy_status;
                write_perf.policy_cmd23 += w->policy_cmd23;
                write_perf.timing_reset += w->timing_reset;
                if (w->policy > write_perf.max_policy)
                    write_perf.max_policy = w->policy;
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
                if (!read_perf.requests)
                    read_perf.first = perf_begin;
                read_perf.last = end;
                ++read_perf.requests;
                read_perf.bytes += perf_bytes;
                read_perf.dma += perf_dma;
                read_perf.storage += perf_data - perf_begin;
                read_perf.usb_in += perf_csw - perf_data;
                read_perf.csw += end - perf_csw;
                read_perf.total += end - perf_begin;
                if (perf_dma > read_perf.max_dma)
                    read_perf.max_dma = perf_dma;
                perf_active = 0;
            } else
#endif
                if ((S.opcode != 0xd1
#if EMMC_WL_SECTORS
                     && S.opcode != 0x15
#endif
                     ) ||
                    S.csw_status)
                if (loader_log_verbose || S.csw_status)
                    val("rockusb csw complete ", S.rounds);
            if (reboot_pending == 1) {
                reboot_pending = 2;
                if (S.csw_status || !kernel_post_message(KERNEL_MSG_REBOOT, KERNEL_SOURCE_USB, 0))
                    reboot_pending = 0;
                return 0; /* Yield, never arm a new CBW before the kernel acts. */
            }
            if (hot_jump) {
                hot_jump = 2;
                if (S.csw_status || !kernel_post_message(KERNEL_MSG_OS_UPDATE, KERNEL_SOURCE_USB, 0))
                    hot_jump = 0;
                return 0;
            }
            if (app_pending) {
                unsigned id = app_pending - 1;
                app_pending = 0;
                if (!S.csw_status && kernel_post_message(KERNEL_MSG_APP_RUN, KERNEL_SOURCE_USB, id))
                    S.bulk_phase = 5;
                return 0;
            }
            S.bulk_phase = 1;
            return bulk_xfer(2, BULK_LEN);
        }
    }
    val("rockusb phase fail event ", e);
    return 0;
}
