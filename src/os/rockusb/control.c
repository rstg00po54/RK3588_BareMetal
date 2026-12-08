#include "internal.h"

int ep0_receive_setup(void) {
    ep0_phase = EP0_SETUP;
    return ep0_transfer(0, ep0_setup_buffer, 8, 2);
}

static int ep0_submit_status(unsigned ep) {
    ep0_phase = EP0_STATUS;
    return ep0_transfer(ep, ep0_setup_buffer, 0, ep0_has_data_stage ? 4 : 3);
}

static int ep0_stall(void) {
    return endpoint_command(0, 4, 0, 0, 0) && ep0_receive_setup();
}

static int ep0_send_data(const unsigned char *p, unsigned n, unsigned len, unsigned other) {
    if (n > len)
        n = len;
    for (unsigned i = 0; i < n; ++i)
        ep0_data_buffer[i] = p[i];
    if (other && n > 1)
        ep0_data_buffer[1] = 7;
    ep0_phase = EP0_DATA;
    ep0_status_endpoint = 0;
    ep0_has_data_stage = 1;
    return ep0_transfer(1, ep0_data_buffer, n, 5);
}

static int ep0_handle_setup(void) {
    struct usb_setup_packet setup;
    usb_setup_decode(ep0_setup_buffer, &setup);
    unsigned bm = setup.bm, req = setup.request, v = setup.value, idx = setup.index,
             len = setup.length;
    ++ep0_setup_count;
    if (bm == 0xc0 && req == 0x51 && !v && !idx && len && usb_config) {
        static const unsigned char pong[] = {'D', 'D', 'R', 'U', 'S', 'B', 'V', 'B'};
        return ep0_send_data(pong, sizeof(pong), len, 0);
    }
    if (ep0_setup_count <= 16)
        debug_val("setup ", ((uint64_t)bm << 56) | ((uint64_t)req << 48) | ((uint64_t)v << 32) |
                                ((uint64_t)idx << 16) | len);
    if (bm == 0x80 && req == 6 && (v >> 8) == 3 && len) {
        struct usb_descriptor_view descriptor;
        if (usb_string_descriptor_lookup(v & 255, idx, &descriptor))
            return ep0_send_data(descriptor.data, descriptor.size, len, 0);
    }
    if (bm == 0x80 && req == 6 && (v & 255) == 0 && idx == 0 && len) {
        struct usb_descriptor_view descriptor;
        if (usb_descriptor_lookup(v >> 8, S.speed, &descriptor)) {
            if ((v >> 8) == 0x0f)
                debug_val("bos reply length ", len < descriptor.size ? len : descriptor.size);
            return ep0_send_data(descriptor.data, descriptor.size, len, descriptor.other_speed);
        }
    }
    if (bm == 0 && req == 5 && v <= 127 && !idx && !len && !usb_config) {
        rk3588_dwc3_write(0xc700, (rk3588_dwc3_read(0xc700) & ~(127U << 3)) | (v << 3));
        ep0_phase = EP0_WAIT_STATUS;
        ep0_status_endpoint = 1;
        ep0_has_data_stage = 0;
        return 1;
    }
    if (bm == 0 && req == 9 && v <= 1 && !idx && !len) {
        /* V5 不回收活动 Bulk TRB；解除配置须冷启动。 */
        if (S.bulk_phase && v != usb_config)
            return 0;
        usb_config = v;
        if (!S.bulk_phase)
            config_reported = 0;
        ep0_phase = EP0_WAIT_STATUS;
        ep0_status_endpoint = 1;
        ep0_has_data_stage = 0;
        return 1;
    }
    if (bm == 0x80 && req == 8 && !v && !idx && len == 1) {
        unsigned char b = (unsigned char)usb_config;
        return ep0_send_data(&b, 1, len, 0);
    }
    if ((bm == 0x80 || bm == 0x81 || bm == 0x82) && req == 0 && !v && len == 2 &&
        (idx == 0 || (bm == 0x82 && (idx == 0x80 || (usb_config && (idx == 1 || idx == 0x81)))))) {
        unsigned char b[2] = {0, 0};
        return ep0_send_data(b, 2, len, 0);
    }
    if (bm == 0x81 && req == 10 && !v && !idx && len == 1 && usb_config) {
        unsigned char b = 0;
        return ep0_send_data(&b, 1, len, 0);
    }
    if (bm == 1 && req == 11 && !v && !idx && !len && usb_config) {
        ep0_phase = EP0_WAIT_STATUS;
        ep0_status_endpoint = 1;
        ep0_has_data_stage = 0;
        return 1;
    }
    ++ep0_stall_count;
    if (ep0_stall_count <= 8)
        debug_val("stall req ", ((uint64_t)bm << 8) | req);
    return ep0_stall();
}

/* Connect Done establishes the negotiated speed. DWC3 gadget drivers
 * modify both control endpoint configurations at this point, without
 * resetting resource allocation or overwriting the live SETUP TRB. */
static int ep0_connect_config(unsigned speed) {
    if (speed > 1)
        return 0;
    for (unsigned ep = 0; ep < 2; ++ep) {
        if (!endpoint_command(ep, 1, (2u << 30) | (64u << 3), (ep << 25) | (1u << 8) | (1u << 10), 0))
            return 0;
    }
    ++ep0_modify_count;
    debug_val("EP0 connect modify ", ep0_modify_count);
    debug_val("EP0 setup start result ", ep0_start_cmd[0]);
    debug_val("EP0 setup HWO ", ep0_trb[3] & 1u);
    return 1;
}
/* 已配置但仅等待下一条 CBW 时，主机复位不能等同于 DMA 故障。
 * 保持 RUN 和 EP0 SETUP 不动，在控制器内结束旧 Bulk OUT，
 * 解除配置并等待新的 SET_ADDRESS / SET_CONFIGURATION。
 * 其他阶段仍失败关闭，尤其不能重放未确认的写盘/自更新。 */
static int usb_idle_recover(void) {
    if (ep0_phase != EP0_SETUP)
        return 0;
    if (!S.bulk_phase)
        return 1;
    if (LOADER_USB_LEGACY || S.bulk_phase != 1 || hot_jump || app_pending || reboot_pending ||
        !bulk_out_resource || !(ep0_trb[3] & 1u) || !(OUT_TRB[3] & 1u) || (IN_TRB[3] & 1u) ||
        !bulk_guards() || !read_guards() || !hot_guards())
        return 0;
    val("USB idle reset: end Bulk OUT resource ", bulk_out_resource);
    /* ENDTRANSFER 无 IOC：等待命令完成及旧 DWC3 DMA 收尾。
     * 参考 Linux DWC3 gadget 的无 IOC 停止路径，至少等待 1 ms。
     * 在确认结束前不得覆盖 TRB 或 DMA 缓冲。 */
    if (!endpoint_end_transfer(2, bulk_out_resource))
        return 0;
    delay(1);
    rk3588_dwc3_write(0xc720, 3);
    if ((rk3588_dwc3_read(0xc720) & 15u) != 3u)
        return 0;
    barrier();
    OUT_TRB[3] = 0;
    IN_TRB[3] = 0;
    barrier();
    if (!bulk_guards() || !read_guards() || !hot_guards())
        return 0;
    bulk_out_resource = 0;
    S.bulk_phase = 0;
    S.tag = S.residue = S.in_len = S.csw_status = S.opcode = 0;
    /* 清掉旧主机的暂存授权，不触碰已安装 APP 或 eMMC 内容。 */
    hot_state = hot_size = hot_done = 0;
    hot_crc = 0;
#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
    write_staged = write_offset = 0;
#endif
#if EMMC_WL_SECTORS
    wl_count = wl_perf_pending = 0;
#endif
#if EMMC_ADMA_FAST
    perf_active = 0;
#endif
    ++usb_recoveries;
    msg("USB idle recovery PASS; EP0 ready for re-enumeration\n");
    return 1;
}
int poll_ep(void) {
    unsigned count = rk3588_dwc3_read(CNT) & 0xfffcu;
    if (count > 256) {
        val("event overflow ", count);
        return 0;
    }
    for (unsigned i = 0; i < count / 4; ++i) {
        barrier();
        uint32_t e = event_ring[event_cursor];
        if (usb_events < 16)
            usb_trace[usb_events] = e;
        if (usb_events != ~0u)
            ++usb_events;
        if ((e & 1u) && usb_device_events != ~0u)
            ++usb_device_events;
        event_cursor = (event_cursor + 1) & 63;
        rk3588_dwc3_write(CNT, 4);
        int ok = 1;
        if (e & 1) {
            if (e & 0xfe)
                return 0;
            unsigned type = (e >> 8) & 15;
            if (type == 7) {
                if (usb_sof_events != ~0u)
                    ++usb_sof_events;
            } else if (type == 1) {
#if EMMC_WL_TUNED_VERIFY
                emmc_write_policy_invalidate();
#endif
                ++usb_reset_count;
                config_reported = usb_config = 0;
                rk3588_dwc3_write(0xc700, rk3588_dwc3_read(0xc700) & ~(127u << 3));
                msg("\nUSB: bus reset received\n");
                ok = usb_idle_recover();
            } else if (type == 2) {
                ++usb_connect_count;
                unsigned speed = rk3588_dwc3_read(DSTS) & 7;
                S.speed = speed;
                debug_val("usb connect speed ", speed);
                ok = LOADER_USB_LEGACY ? speed <= 1 : ep0_connect_config(speed);
            } else if (type == 0) {
#if EMMC_WL_TUNED_VERIFY
                emmc_write_policy_invalidate();
#endif
                config_reported = usb_config = 0;
                msg("usb disconnect\n");
                ok = usb_idle_recover();
            } else if (type == 9 || type == 11) {
                ok = 0;
            }
        } else {
            unsigned ep = (e >> 1) & 31, type = (e >> 6) & 15, st = (e >> 12) & 15;
            if (ep > 1) {
                /* 已停止的旧 Bulk 端点可能还有排队事件；不可再解释成 CBW。 */
                if (ep <= 3 && !S.bulk_phase && usb_recoveries)
                    continue;
                if (ep > 3 || !bulk_event(ep, type, st, e))
                    return 0;
                continue;
            }
            if (type == 1) {
                if ((st & 1) || (ep0_trb[3] & 1))
                    ok = 0;
                else if (ep0_phase == EP0_SETUP && ep == 0)
                    ok = !(ep0_trb[2] & 0xffffff) && ep0_handle_setup();
                else if (ep0_phase == EP0_DATA && ep == 1)
                    ep0_phase = EP0_WAIT_STATUS;
                else if (ep0_phase == EP0_STATUS && ep == ep0_status_endpoint) {
                    if (usb_config && !config_reported) {
                        config_reported = 1;
                        debug_msg("USB: configured\n");
                        if (!bulk_start())
                            return 0;
                    }
                    ok = ep0_receive_setup();
                } else
                    ok = 0;
            } else if (type == 3 && (st & 3) == 2 && ep0_phase == EP0_WAIT_STATUS && ep == ep0_status_endpoint)
                ok = ep0_submit_status(ep);
        }
        if (!ok) {
            val("ep0 fail event ", e);
            val("phase ", ep0_phase);
            val("trb size ", ep0_trb[2]);
            val("trb ctrl ", ep0_trb[3]);
            return 0;
        }
    }
    return 1;
}
