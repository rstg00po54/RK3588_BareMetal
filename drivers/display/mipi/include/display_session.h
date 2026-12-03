/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef RK3588_DISPLAY_SESSION_H
#define RK3588_DISPLAY_SESSION_H
#include "fb_draw.h"

/* EBF410125 固定板级会话。调用者零初始化，独占显示硬件与
 * 0x10000000..0x107fffff；状态不能跨应用复制或重新初始化。
 * 当前仅支持冷态启动一次。失败后调用 shutdown（若 started），
 * 结束后必须断电恢复；不保证持久扫描或重新初始化。 */
struct display_session {
    void (*log)(const char *);
    unsigned started, ready, flushed, enable_attempted, active, closed;
    /* 以下为内部硬件清理标记，调用者不可修改。 */
    unsigned panel, host, phy, video, region, window, irq, panel_ready;
};
int display_init(struct display_session *s, void (*log)(const char *));
int display_get_surface(const struct display_session *s, struct fb_surface *fb);
int display_flush(struct display_session *s);
int display_enable(struct display_session *s);
/* 每单位 50ms，最多120单位；监测 VOP/DSI 错误。 */
int display_monitor(struct display_session *s, unsigned intervals);
int display_shutdown(struct display_session *s);
#endif
