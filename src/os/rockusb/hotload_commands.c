#include "internal.h"

/* 私有 CBW 命令 d0..d8，非原厂 rkdeveloptool 扩展。
 * d0: size/crc32 (CDB+1/+5 LE); d1: offset LE + 512B OUT;
 * d2: verify; d3: run after CSW; d4: 20B status IN.
 * 状态 0 idle, 1 receiving, 2 verified, 3 invalid. */
int hot_command(const volatile unsigned char *p, unsigned op) {
    if (p[14] != 16 || !hot_cpu_ok() || !hot_guards())
        return 0;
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
        for (unsigned i = 0; i < 128; ++i)
            out[i] = 0;
        put_le(out, 0x31534852u); /* RHS1 */
        put_le(out + 4, config4);
        put_le(out + 8, storage_ready);
        put_le(out + 12, card ? card->sectors : 0);
        put_le(out + 16, hot_state);
        put_le(out + 20, app_display_touched());
        put_le(out + 24, rk3588_dwc3_read(DCTL));
        put_le(out + 28, rk3588_dwc3_read(DSTS));
        put_le(out + 32, rk3588_dwc3_read(CNT));
        put_le(out + 36, 0x1101);
        for (unsigned id = 0; id < DDR_APP_COUNT; ++id) {
            unsigned off = 40 + 16 * id;
            put_le(out + off, app_get(id)->size);
            put_le(out + off + 4, app_get(id)->crc);
            put_le(out + off + 8, app_get(id)->runs);
            put_le(out + off + 12, app_get(id)->result);
        }
#if LOADER_DISPLAY
        put_le(out + 88, 0x31505344u); /* DSP1 */
        put_le(out + 92, app_display_state());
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
    if (p[12] != 0)
        return 0;
    if (op == 0xd1 && S.residue == HOT_CHUNK) {
        unsigned offset = get_le(p + 16);
        if (hot_state != 1 || offset != hot_done || hot_done > hot_size ||
            HOT_CHUNK > hot_size - hot_done)
            return 0;
        S.bulk_phase = 4;
        return bulk_xfer(2, HOT_CHUNK);
    }
    if (S.residue)
        return 0;
#if LOADER_DISPLAY
    if (op == 0xdd) {
        unsigned action = get_le(p + 16);
        if ((action == 1 && !resident_display_on()) || (action == 2 && !resident_display_off()))
            S.csw_status = 0;
        return rock_csw();
    }
#endif
    if (op == 0xde) {
        if (rockusb_can_reboot() && !kernel_reboot_prepare()) {
            reboot_pending = 1;
            S.csw_status = 0;
        }
        return rock_csw();
    }
#if LOADER_SELF_UPDATE
    if (op == 0xdf) {
        unsigned size = get_le(p + 20);
        uint32_t crc = get_le(p + 24);
        unsigned ready = hot_state == 2 && hot_size == size && hot_done == size && size >= 512u &&
                         size <= HOT_MAX && size <= boot_image_limit() && !(size % 512u) &&
                         hot_crc == crc && get_le(p + 16) == 0x31445055u && storage_ready &&
                         !app_display_touched() && !app_pending && !hot_jump && !reboot_pending &&
                         read_guards() && hot_checksum() == crc &&
                         *(const volatile uint32_t *)HOT_BASE == 0xd5034fdfu;
        hot_state = 3; /* one-shot commit, including failure */
        if (!ready) {
            msg("Loader update refused: stage or state invalid\n");
            return rock_csw();
        }
        if (emmc_probe_install_loader((const volatile uint8_t *)HOT_BASE, size, crc) ||
            !read_guards() || !hot_guards()) {
            storage_ready = 0;
            msg("Loader update failed; do not reboot before rescue\n");
            return rock_csw();
        }
        S.csw_status = 0;
        msg("Loader update verified; reboot separately\n");
        return rock_csw();
    }
#endif
    if (op == 0xd8) {
        raw_text("\033[2J\033[H");
        shell_prompt();
        S.csw_status = 0;
    } else if (op == 0xd5) {
        if (app_install(get_le(p + 16)))
            S.csw_status = 0;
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
        if (app_display_touched()) {
            msg("hot run refused: display touched; cold boot required\n");
            return rock_csw();
        }
        if (hot_state == 2 && hot_done == hot_size && hot_size && hot_checksum() == hot_crc &&
            *(const volatile uint32_t *)HOT_BASE == 0xd5034fdfu) {
            S.csw_status = 0;
            hot_jump = 1;
        }
    }
    return rock_csw();
}
