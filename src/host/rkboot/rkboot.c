/* rkboot: 自研常驻 Loader 的主机端工具，不依赖 rkdeveloptool。 */
#define _POSIX_C_SOURCE 200809L
#define _FILE_OFFSET_BITS 64
#include <libusb.h>
#include <errno.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <wchar.h>
#else
#include <unistd.h>
#include <readline/readline.h>
#include <readline/history.h>
#endif
#include "loader_memory_map.h"
#include "usb_identity.h"
#include "loader_flash_image.h"

/* 主机平台适配：保持 RockUSB 协议和写入保护完全一致。 */
#ifdef _WIN32
typedef int64_t file_offset_t;
#define file_seek _fseeki64
#define file_tell _ftelli64
static wchar_t *utf8_path(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    if (!n)
        return NULL;
    wchar_t *p = malloc((size_t)n * sizeof *p);
    if (!p)
        return NULL;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, p, n)) {
        free(p);
        return NULL;
    }
    return p;
}
static FILE *file_open(const char *path, const char *mode) {
    wchar_t *p = utf8_path(path);
    if (!p) {
        errno = EINVAL;
        return NULL;
    }
    FILE *f = NULL;
    if (!strcmp(mode, "wbx")) {
        /* 必须原子独占创建：绝不覆盖既有备份。 */
        int fd = _wopen(p, _O_WRONLY | _O_CREAT | _O_EXCL | _O_BINARY, _S_IREAD | _S_IWRITE);
        if (fd >= 0) {
            f = _fdopen(fd, "wb");
            if (!f)
                _close(fd);
        }
    } else
        f = _wfopen(p, L"rb");
    free(p);
    return f;
}
static void wait_200ms(void) {
    Sleep(200);
}
#else
typedef off_t file_offset_t;
#define file_seek fseeko
#define file_tell ftello
#define file_open fopen
static void wait_200ms(void) {
    const struct timespec interval = {0, 200000000};
    nanosleep(&interval, NULL);
}
#endif

#define SECTOR 512u
#define MAX_RW 128u
struct link {
    libusb_device_handle *dev;
    uint32_t tag;
    uint32_t capacity;
    unsigned group;
    unsigned timeout_override;
};

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(unsigned char *p, uint32_t v) {
    for (unsigned n = 0; n < 4; ++n)
        p[n] = (unsigned char)(v >> (8 * n));
}
/* Keep the ROM descriptor guard so legacy OS firmware is not a ROM target. */
static int rom_device(const struct libusb_device_descriptor *d) {
    return d->idVendor == RK_USB_ROM_VID && d->idProduct == RK_USB_ROM_PID &&
           !(d->bcdUSB & 1);
}
static int loader_device(const struct libusb_device_descriptor *d) {
    return d->idVendor == RK_USB_DEV_VID && d->idProduct == RK_USB_LOADER_PID;
}
static int own_os(const struct libusb_device_descriptor *d) {
    return d->idVendor == RK_USB_DEV_VID && d->idProduct == RK_USB_OS_PID &&
           d->bcdDevice >= 0x1101;
}
static int related_device(const struct libusb_device_descriptor *d) {
    return (d->idVendor == RK_USB_ROM_VID && d->idProduct == RK_USB_ROM_PID) ||
           (d->idVendor == RK_USB_DEV_VID &&
            (d->idProduct == RK_USB_LOADER_PID || d->idProduct == RK_USB_OS_PID));
}
static int open_loader(libusb_context *ctx, struct link *l) {
    libusb_device **list = NULL, *found = NULL;
    ssize_t n = libusb_get_device_list(ctx, &list);
    unsigned matches = 0;
    if (n < 0)
        return -1;
    for (ssize_t i = 0; i < n; ++i) {
        struct libusb_device_descriptor d;
        if (!libusb_get_device_descriptor(list[i], &d) && own_os(&d)) {
            found = list[i];
            ++matches;
        }
    }
    int rc = -1;
    if (matches == 1) {
        struct libusb_config_descriptor *cfg = NULL;
        if (!libusb_get_active_config_descriptor(found, &cfg)) {
            if (cfg->bNumInterfaces == 1 && cfg->interface[0].num_altsetting == 1) {
                const struct libusb_interface_descriptor *f = &cfg->interface[0].altsetting[0];
                unsigned eps = 0;
                for (unsigned j = 0; j < f->bNumEndpoints; ++j) {
                    const struct libusb_endpoint_descriptor *e = &f->endpoint[j];
                    if ((e->bmAttributes & 3u) != LIBUSB_TRANSFER_TYPE_BULK)
                        continue;
                    if (e->bEndpointAddress == 1)
                        eps |= 1;
                    if (e->bEndpointAddress == 0x81)
                        eps |= 2;
                }
                if (f->bInterfaceNumber == 0 && f->bAlternateSetting == 0 &&
                    f->bInterfaceClass == 0xff && f->bInterfaceSubClass == 6 &&
                    f->bInterfaceProtocol == 5 && f->bNumEndpoints == 2 && eps == 3)
                    rc = libusb_open(found, &l->dev);
            }
            libusb_free_config_descriptor(cfg);
        }
    }
    libusb_free_device_list(list, 1);
    if (rc || !l->dev) {
        fprintf(stderr, "需要唯一的自研 OS，找到 %u 台；检查 USB 和权限。\n", matches);
        return -1;
    }
    rc = libusb_claim_interface(l->dev, 0);
    if (rc) {
        fprintf(stderr, "USB 接口占用失败：%s\n", libusb_error_name(rc));
        libusb_close(l->dev);
        l->dev = NULL;
        return -1;
    }
    return 0;
}
/* Match the USB stage identifiers used by find_stage(). No device I/O. */
static const char *device_mode(const struct libusb_device_descriptor *d) {
    if (loader_device(d))
        return "LOADER";
    if (rom_device(d))
        return "MASKROM";
    if (own_os(d))
        return "OS";
    return "UNKNOWN";
}
static int list_devices(libusb_context *ctx) {
    libusb_device **list = NULL;
    ssize_t n = libusb_get_device_list(ctx, &list);
    if (n < 0)
        return -1;
    for (ssize_t i = 0; i < n; ++i) {
        struct libusb_device_descriptor d;
        if (libusb_get_device_descriptor(list[i], &d))
            continue;
        if (related_device(&d))
            printf("%03u:%03u %04x:%04x %s\n", libusb_get_bus_number(list[i]),
                   libusb_get_device_address(list[i]), d.idVendor, d.idProduct,
                   device_mode(&d));
    }
    libusb_free_device_list(list, 1);
    return 0;
}
static int bulk(struct link *l, unsigned char ep, unsigned char *p, unsigned len,
                unsigned timeout) {
    int done = 0;
    int rc = libusb_bulk_transfer(l->dev, ep, p, (int)len, &done, timeout);
    if (rc || done != (int)len) {
        fprintf(stderr, "USB 传输失败：ep=%02x %d/%u (%s)\n", ep, done, len, libusb_error_name(rc));
        return -1;
    }
    return 0;
}
static void cbw_make(unsigned char p[31], uint32_t tag, unsigned op, unsigned in, unsigned len,
                     uint32_t lba, unsigned count, unsigned cdb_len) {
    memset(p, 0, 31);
    put32(p, 0x43425355u);
    put32(p + 4, tag);
    put32(p + 8, len);
    p[12] = in ? 0x80 : 0;
    p[14] = (unsigned char)cdb_len;
    p[15] = (unsigned char)op;
    if (cdb_len == 10) {
        for (unsigned n = 0; n < 4; ++n)
            p[17 + n] = (unsigned char)(lba >> (24 - 8 * n));
        p[22] = (unsigned char)(count >> 8);
        p[23] = (unsigned char)count;
    }
}
static int command_args(struct link *l, unsigned op, unsigned in, unsigned char *data, unsigned len,
                        uint32_t lba, unsigned count, unsigned cdb_len, const unsigned char *args,
                        unsigned args_len) {
    unsigned char p[31], csw[13];
    uint32_t tag = ++l->tag;
    cbw_make(p, tag, op, in, len, lba, count, cdb_len);
    if (args_len) {
        if (!args || cdb_len != 16 || args_len > 15)
            return -1;
        memcpy(p + 16, args, args_len);
    }
    unsigned wait = l->timeout_override;
    if (bulk(l, 1, p, sizeof p, wait ? wait : 5000) ||
        (len && bulk(l, in ? 0x81 : 1, data, len, wait ? wait : 10000)) ||
        bulk(l, 0x81, csw, sizeof csw, wait ? wait : (op == 0x25 ? 180000 : 10000)))
        return -1;
    if (le32(csw) != 0x53425355u || le32(csw + 4) != tag || le32(csw + 8) || csw[12]) {
        fprintf(stderr, "命令 %02x 失败，CSW status=%u residue=%" PRIu32 "\n", op, csw[12],
                le32(csw + 8));
        return -1;
    }
    return 0;
}
static int command(struct link *l, unsigned op, unsigned in, unsigned char *data, unsigned len,
                   uint32_t lba, unsigned count, unsigned cdb_len) {
    return command_args(l, op, in, data, len, lba, count, cdb_len, NULL, 0);
}
static uint32_t crc32(const unsigned char *p, unsigned n) {
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *p++;
        for (unsigned i = 0; i < 8; ++i)
            c = (c >> 1) ^ ((c & 1u) ? 0xedb88320u : 0);
    }
    return ~c;
}
static uint16_t crc16(const unsigned char *p, unsigned n) {
    uint16_t c = 0xffffu;
    while (n--) {
        c ^= (uint16_t)*p++ << 8;
        for (unsigned i = 0; i < 8; ++i)
            c = (uint16_t)((c << 1) ^ ((c & 0x8000u) ? 0x1021u : 0));
    }
    return c;
}
static int raw_image_limit(const char *path, unsigned char *buf, unsigned *len, int code472,
                           unsigned limit) {
    FILE *f = file_open(path, "rb");
    if (!f) {
        perror(path);
        return -1;
    }
    size_t n = fread(buf, 1, limit, f);
    int invalid = ferror(f) || fgetc(f) != EOF || ferror(f);
    fclose(f);
    if (invalid || n < 4 || n % 4 || (code472 && le32(buf) != 0xd5034fdfu)) {
        fprintf(stderr, "镜像格式不符：%s（要求4字节对齐、最多%u KiB；执行命令须为原始镜像）\n", path,
                limit / 1024u);
        return -1;
    }
    *len = (unsigned)n;
    if (code472) {
        unsigned padded = (*len + 511u) & ~511u;
        memset(buf + *len, 0, padded - *len);
        *len = padded;
    }
    return 0;
}
static int raw_image(const char *path, unsigned char *buf, unsigned *len, int code472) {
    return raw_image_limit(path, buf, len, code472, 65536u);
}
/* Legacy devices leave these snapshot words zero. New devices report
 * independent upload and persistent boot bounds, never infer one from the other. */
static int image_limits(const uint32_t snap[32], unsigned *upload, unsigned *boot) {
    *upload = *boot = LM_LOADER_LEGACY_MAX;
    if (snap[26] != 0x32445055u)
        return 0;
    if (snap[27] < LM_LOADER_LEGACY_MAX || snap[27] > LM_DDR_IMAGE_MAX ||
        snap[28] < LM_LOADER_LEGACY_MAX || snap[28] > snap[27] || ((snap[27] | snap[28]) & 511u))
        return -1;
    *upload = snap[27];
    *boot = snap[28];
    return 0;
}
static int snapshot(struct link *l, uint32_t s[32]);
static unsigned char *read_code472(const char *path, unsigned limit, unsigned *len) {
    FILE *f = file_open(path, "rb");
    unsigned char *p = NULL;
    if (!f) {
        perror(path);
        return NULL;
    }
    if (file_seek(f, 0, SEEK_END))
        goto fail;
    file_offset_t n = file_tell(f);
    if (n < 4 || (uint64_t)n > limit || n % 4 || file_seek(f, 0, SEEK_SET))
        goto fail;
    *len = ((unsigned)n + 511u) & ~511u;
    if (*len > limit)
        goto fail;
    p = calloc(1, *len);
    if (!p || fread(p, 1, (size_t)n, f) != (size_t)n || fgetc(f) != EOF || ferror(f) ||
        le32(p) != 0xd5034fdfu)
        goto fail;
    fclose(f);
    return p;
fail:
    fprintf(stderr, "CODE472 文件无效或超过当前设备容量 %u bytes: %s\n", limit, path);
    free(p);
    fclose(f);
    return NULL;
}
static int upload_verified(struct link *l, unsigned char *image, unsigned len) {
    unsigned char status[20], args[8];
    if (command(l, 0xd4, 1, status, sizeof status, 0, 0, 16) || le32(status + 16) != 0x05000000u)
        return -1;
    uint32_t crc = crc32(image, len);
    put32(args, len);
    put32(args + 4, crc);
    if (command_args(l, 0xd0, 0, NULL, 0, 0, 0, 16, args, 8))
        return -1;
    for (unsigned off = 0; off < len; off += 512) {
        put32(args, off);
        if (command_args(l, 0xd1, 0, image + off, 512, 0, 0, 16, args, 4))
            return -1;
    }
    l->timeout_override = 10000u + len / 1024u * 10u;
    int rc = command(l, 0xd2, 0, NULL, 0, 0, 0, 16);
    l->timeout_override = 0;
    if (rc || command(l, 0xd4, 1, status, sizeof status, 0, 0, 16) || le32(status) != 2 ||
        le32(status + 4) != len || le32(status + 8) != len || le32(status + 12) != crc ||
        le32(status + 16) != 0x05000000u)
        return -1;
    printf("上传 CRC32 PASS: %u bytes, %08" PRIx32 "\n", len, crc);
    fflush(stdout);
    return 0;
}
static int hotload(struct link *l, const char *path, int run) {
    unsigned len, upload, boot;
    uint32_t snap[32];
    if (snapshot(l, snap) || image_limits(snap, &upload, &boot))
        return -1;
    unsigned char *image = read_code472(path, upload, &len);
    if (!image)
        return -1;
    int rc = upload_verified(l, image, len);
    free(image);
    if (rc)
        return -1;
    if (run) {
        if (command(l, 0xd3, 0, NULL, 0, 0, 0, 16))
            return -1;
        puts("RUN 命令发送完成。");
    }
    return 0;
}
static const char *const app_names[] = {"app", "mipi", "emmc"};
static int snapshot(struct link *l, uint32_t s[32]) {
    unsigned char raw[128];
    if (command(l, 0xd7, 1, raw, sizeof raw, 0, 0, 16))
        return -1;
    for (unsigned i = 0; i < 32; ++i)
        s[i] = le32(raw + 4 * i);
    return s[0] == 0x31534852u && s[9] == 0x1101u ? 0 : -1;
}
static int run_app(struct link *l, unsigned kind) {
    uint32_t s[32];
    unsigned char args[4];
    if (kind > 2 || snapshot(l, s))
        return -1;
    if (!s[10 + 4 * kind] || (kind == 1 && s[5])) {
        fprintf(stderr, "%s 未安装，或 MIPI 已运行过需冷启动。\n", app_names[kind]);
        return -1;
    }
    unsigned index = 10 + 4 * kind;
    uint32_t before = s[index + 2], size = s[index], crc = s[index + 1];
    put32(args, kind);
    if (command_args(l, 0xd6, 0, NULL, 0, 0, 0, 16, args, 4))
        return -1;
    printf("%s: RUN 已确认，等待应用返回...\n", app_names[kind]);
    fflush(stdout);
    /* V11.1 在应用退出后才重新提交 USB OUT TRB。
     * 只发一次只读状态查询；超时不重试，不执行后续队列。 */
    l->timeout_override = 60000;
    int rc = snapshot(l, s);
    l->timeout_override = 0;
    if (rc || s[index] != size || s[index + 1] != crc || s[index + 2] != before + 1u) {
        fputs("应用完成状态未确认；检查 UART，不重发 RUN。\n", stderr);
        return -1;
    }
    printf("%s: runs=%" PRIu32 " result=%08" PRIx32 "\n", app_names[kind], s[index + 2],
           s[index + 3]);
    return s[index + 3] ? -1 : 0;
}
static int app_upload(struct link *l, const char *path, int run) {
    unsigned char image[65536], args[4];
    unsigned len;
    uint32_t s[32];
    if (raw_image(path, image, &len, 0) || len < 20 || le32(image) != 0x31504144u ||
        le32(image + 4) != 1 || le32(image + 8) != 16 || le32(image + 12) > 2) {
        fputs("需要 DAP1 ABI1 原始应用镜像。\n", stderr);
        return -1;
    }
    unsigned kind = le32(image + 12);
    if (snapshot(l, s))
        return -1;
    if (run && kind == 1 && s[5]) {
        fputs("MIPI 本次上电已尝试初始化；重复运行被保护机制拒绝。未上传或执行应用。\n"
              "如需重复测试，请断电重新进入 MaskROM，再使用 rkboot boot。\n",
              stderr);
        return -1;
    }
    unsigned padded = (len + 511u) & ~511u;
    memset(image + len, 0, padded - len);
    if (upload_verified(l, image, padded))
        return -1;
    put32(args, kind);
    if (command_args(l, 0xd5, 0, NULL, 0, 0, 0, 16, args, 4) || snapshot(l, s) ||
        s[10 + 4 * kind] != padded || s[11 + 4 * kind] != crc32(image, padded))
        return -1;
    printf("%s 已安装：%u bytes\n", app_names[kind], padded);
    return run ? run_app(l, kind) : 0;
}
static int reboot_board(struct link *l) {
    uint32_t s[32];
    if (snapshot(l, s))
        return -1;
    if (s[24] != 0x31545352u) {
        fputs("Loader 不支持 reboot；先更新 Loader。\n", stderr);
        return -1;
    }
    l->timeout_override = 30000;
    int rc = command(l, 0xde, 0, NULL, 0, 0, 0, 16);
    l->timeout_override = 0;
    if (rc)
        return -1;
    puts("reboot 命令发送完成。");
    return 0;
}
static int shell_command(struct link *l, const char *cmd) {
    if (!strcmp(cmd, "reboot"))
        return reboot_board(l);
    uint32_t s[32];
    if (!strcmp(cmd, "display on") || !strcmp(cmd, "display off") ||
        !strcmp(cmd, "display status")) {
        if (snapshot(l, s))
            return -1;
        if (s[22] != 0x31505344u) {
            fputs("Loader 未启用常驻显示。\n", stderr);
            return -1;
        }
        unsigned action = !strcmp(cmd, "display on") ? 1 : !strcmp(cmd, "display off") ? 2 : 0;
        if (action) {
            if ((action == 1 && (s[23] || s[5])) || (action == 2 && s[23] != 1)) {
                fputs("显示状态不允许此操作；不能重复初始化。\n", stderr);
                return -1;
            }
            unsigned char args[4];
            put32(args, action);
            l->timeout_override = 30000;
            int rc = command_args(l, 0xdd, 0, NULL, 0, 0, 0, 16, args, 4);
            l->timeout_override = 0;
            if (rc || snapshot(l, s) || s[22] != 0x31505344u || s[23] != (action == 1 ? 1u : 2u))
                return -1;
        }
        const char *states[] = {"冷态", "持续显示", "已关闭（须冷启动）", "故障（须冷启动）"};
        printf("display: %s\n", s[23] < 4 ? states[s[23]] : "未知");
        return 0;
    }
    if (!strcmp(cmd, "help")) {
        puts("help | version | status | apps | usb | emmc | run app | run mipi | run emmc | "
             "display on/off/status | reboot | clear | clear-uart | exit");
        return 0;
    }
    if (!strcmp(cmd, "clear") || !strcmp(cmd, "cls")) {
        fputs("\033[2J\033[H", stdout);
        fflush(stdout);
        return 0;
    }
    if (!strcmp(cmd, "mipi"))
        return run_app(l, 1);
    if (!strcmp(cmd, "clear-uart"))
        return command(l, 0xd8, 0, NULL, 0, 0, 0, 16);
    for (unsigned i = 0; i < 3; ++i) {
        char name[32];
        snprintf(name, sizeof name, "run %s", app_names[i]);
        if (!strcmp(cmd, name))
            return run_app(l, i);
    }
    if (strcmp(cmd, "version") && strcmp(cmd, "status") && strcmp(cmd, "apps") &&
        strcmp(cmd, "usb") && strcmp(cmd, "emmc"))
        return -1;
    if (snapshot(l, s))
        return -1;
    if (!strcmp(cmd, "version"))
        printf("Loader %04" PRIx32 "\n", s[9]);
    else if (!strcmp(cmd, "apps")) {
        for (unsigned i = 0; i < 3; ++i)
            printf("%s: %" PRIu32 " bytes, CRC=%08" PRIx32 ", runs=%" PRIu32 ", result=%08" PRIx32
                   "\n",
                   app_names[i], s[10 + 4 * i], s[11 + 4 * i], s[12 + 4 * i], s[13 + 4 * i]);
        printf("MIPI attempted=%" PRIu32 "\n", s[5]);
    } else if (!strcmp(cmd, "usb"))
        printf("configured=%" PRIu32 " DCTL=%08" PRIx32 " DSTS=%08" PRIx32 " events=%" PRIu32 "\n",
               s[1], s[6], s[7], s[8]);
    else
        printf("USB=%" PRIu32 " eMMC=%" PRIu32 " sectors=%" PRIu32 " upload=%" PRIu32
               " MIPI=%" PRIu32 "\n",
               s[1], s[2], s[3], s[4], s[5]);
    return 0;
}
/* Readline 的括号粘贴回调：整段捕获，不把多行提前回显。
 * 单行粘贴仍作为普通可编辑输入，多行在空提示符处进入顺序队列。 */
#define PASTE_MAX 8192u
#ifndef _WIN32
static char paste_batch[PASTE_MAX + 1];
static const char *const shell_words[] = {
    "help",    "version", "status", "apps",       "usb",    "emmc", "run",  "mipi",
    "display", "clear",   "cls",    "clear-uart", "reboot", "exit", "quit", NULL};
static char *completion_word(const char *text, int state) {
    static unsigned i;
    static const char *const *words;
    if (!state) {
        i = 0;
        static const char *const display_words[] = {"on", "off", "status", NULL};
        words = !strncmp(rl_line_buffer, "run ", 4)       ? app_names
                : !strncmp(rl_line_buffer, "display ", 8) ? display_words
                                                          : shell_words;
    }
    size_t len = strlen(text);
    while (words == app_names ? i < 3 : words[i] != NULL) {
        const char *word = words[i++];
        if (!strncmp(text, word, len))
            return strdup(word);
    }
    return NULL;
}
static char **completion(const char *text, int start, int end) {
    (void)end;
    rl_attempted_completion_over = 1;
    if (start && strncmp(rl_line_buffer, "run ", 4) && strncmp(rl_line_buffer, "display ", 8))
        return NULL;
    return rl_completion_matches(text, completion_word);
}
static int capture_paste(int count, int key) {
    (void)count;
    (void)key;
    static const char stop[] = "\033[201~";
    char buf[PASTE_MAX + 1];
    unsigned n = 0, matched = 0;
    int bad = 0;
    for (;;) {
        int ch = rl_read_key();
        if (ch < 0 || ch == 0)
            return rl_ding();
        if (ch == (unsigned char)stop[matched]) {
            if (++matched == sizeof stop - 1)
                break;
            continue;
        }
        if (matched) {
            /* 嵌入控制序列不是受支持的 Shell 命令，丢弃整段。 */
            bad = 1;
            matched = 0;
            if (ch == (unsigned char)stop[0]) {
                matched = 1;
                continue;
            }
        }
        if (ch == '\r')
            ch = '\n';
        if ((ch < 32 && ch != '\n' && ch != '\t') || ch == 127)
            bad = 1;
        if (n < PASTE_MAX)
            buf[n++] = (char)ch;
        else
            bad = 1;
    }
    if (bad)
        return rl_ding();
    buf[n] = 0;
    if (!strchr(buf, '\n')) {
        rl_insert_text(buf);
        return 0;
    }
    if (rl_end != 0) {
        rl_ding();
        return 0;
    }
    memcpy(paste_batch, buf, n + 1);
    rl_done = 1;
    return 0;
}
#endif
static int execute_line(struct link *l, char *line, int echo) {
    while (*line == ' ' || *line == '\t')
        ++line;
    size_t n = strlen(line);
    while (n && (line[n - 1] == ' ' || line[n - 1] == '\t' || line[n - 1] == '\r' ||
                 line[n - 1] == '\n'))
        line[--n] = 0;
    if (!n)
        return 0;
    if (echo) {
        printf("rk3588-usb> %s\n", line);
        fflush(stdout);
    }
    if (!strcmp(line, "exit") || !strcmp(line, "quit"))
        return 1;
    if (n >= 128) {
        fputs("命令过长，停止队列。\n", stderr);
        return -1;
    }
#ifndef _WIN32
    add_history(line);
#endif
    if (shell_command(l, line)) {
        fputs("命令失败；停止后续队列。检查 UART，不自动重试。\n", stderr);
        return -1;
    }
    return !strcmp(line, "reboot") ? 1 : 0;
}
static int shell_loop(struct link *l) {
    int rc = 0;
    puts("RK3588 USB Shell; type help");
#ifdef _WIN32
    char line[1024];
    int interactive = _isatty(_fileno(stdin));
    for (;;) {
        if (interactive) {
            fputs("rk3588-usb> ", stdout);
            fflush(stdout);
        }
        if (!fgets(line, sizeof line, stdin)) {
            if (ferror(stdin))
                rc = -1;
            break;
        }
        if (!strchr(line, '\n') && !feof(stdin)) {
            fputs("命令过长，停止队列。\n", stderr);
            rc = -1;
            break;
        }
        if ((rc = execute_line(l, line, !interactive)))
            break;
    }
#else
    using_history();
    stifle_history(256);
    if (!isatty(STDIN_FILENO)) {
        char *line = NULL;
        size_t size = 0;
        while (getline(&line, &size, stdin) >= 0 && !(rc = execute_line(l, line, 1))) {
        }
        free(line);
    } else {
        rl_initialize();
        rl_readline_name = "rkboot";
        rl_attempted_completion_function = completion;
        rl_variable_bind("enable-bracketed-paste", "on");
        rl_bind_keyseq("\033[200~", capture_paste);
        for (;;) {
            paste_batch[0] = 0;
            char *line = readline("rk3588-usb> ");
            if (!line)
                break;
            if (paste_batch[0]) {
                char *save = NULL;
                for (char *p = strtok_r(paste_batch, "\n", &save); p;
                     p = strtok_r(NULL, "\n", &save))
                    if ((rc = execute_line(l, p, 1)))
                        break;
            } else
                rc = execute_line(l, line, 0);
            free(line);
            if (rc)
                break;
        }
    }
    clear_history();
#endif
    return rc < 0 ? -1 : 0;
}
/* Use a monotonic clock on both native Windows and Linux/WSL. */
static uint64_t usb_clock_ms(void) {
#ifdef _WIN32
    return (uint64_t)GetTickCount64();
#else
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now))
        return 0;
    return (uint64_t)now.tv_sec * 1000u + (uint64_t)now.tv_nsec / 1000000u;
#endif
}
/* One origin for the entire invocation; phase-local clocks only throttle reports. */
static uint64_t rkboot_started_ms;
static void usb_elapsed(void) {
    uint64_t now = usb_clock_ms();
    uint64_t elapsed = now >= rkboot_started_ms ? now - rkboot_started_ms : 0;
    fprintf(stderr, "[%" PRIu64 ".%03" PRIu64 "s] USB: ", elapsed / 1000u, elapsed % 1000u);
}
/* Download progress is transport progress, not a claim about execution. */
static void download_progress(const char *name, unsigned done, unsigned total) {
    if (done != total && (done % 16384u || total - done <= 2u))
        return;
    unsigned tenths = (unsigned)((uint64_t)done * 1000u / total);
    usb_elapsed();
    fprintf(stderr, "%s 下载进度: %.2f/%.2f KB (%u.%u%%)\n",
            name, done / 1024.0, total / 1024.0, tenths / 10u, tenths % 10u);
}
static const char *usb_stage_name(int stage) {
    switch (stage) {
        case 0: return "MaskROM " RK_USB_ROM_ID;
        case 1: return "SRAM Loader " RK_USB_LOADER_ID;
        case 2: return "DDR OS " RK_USB_OS_ID;
        case 3: return "SRAM Loader / DDR OS";
        case 4: return "MaskROM / SRAM Loader / DDR OS";
        default: return "未知阶段";
    }
}
static int stage_matches(int stage, const struct libusb_device_descriptor *d) {
    return ((stage == 0 || stage == 4) && rom_device(d)) ||
           ((stage == 1 || stage == 3 || stage == 4) && loader_device(d)) ||
           ((stage == 2 || stage == 3 || stage == 4) && own_os(d));
}
/* Keep the callback short: no USB open, transfer, or enumeration in it.
 * This CLI has one libusb event-handling thread (the calling thread). */
struct usb_watch {
    libusb_hotplug_callback_handle callbacks[3];
    unsigned registered;
    unsigned changed;
};
static int LIBUSB_CALL usb_changed(libusb_context *ctx, libusb_device *dev,
                                  libusb_hotplug_event event, void *user) {
    (void)ctx;
    (void)dev;
    (void)event;
    struct usb_watch *watch = user;
    watch->changed = 1;
    return 0;
}
static void usb_watch_stop(libusb_context *ctx, struct usb_watch *watch) {
    while (watch->registered)
        libusb_hotplug_deregister_callback(ctx, watch->callbacks[--watch->registered]);
}
static int usb_watch_start(libusb_context *ctx, struct usb_watch *watch) {
    const int ids[][2] = {
        {RK_USB_ROM_VID, RK_USB_ROM_PID},
        {RK_USB_DEV_VID, RK_USB_LOADER_PID},
        {RK_USB_DEV_VID, RK_USB_OS_PID}
    };
    if (!libusb_has_capability(LIBUSB_CAP_HAS_HOTPLUG))
        return 0;
    for (unsigned i = 0; i < sizeof ids / sizeof ids[0]; ++i) {
        int rc = libusb_hotplug_register_callback(
            ctx, LIBUSB_HOTPLUG_EVENT_DEVICE_ARRIVED | LIBUSB_HOTPLUG_EVENT_DEVICE_LEFT,
            0, ids[i][0], ids[i][1], LIBUSB_HOTPLUG_MATCH_ANY,
            usb_changed, watch, &watch->callbacks[i]);
        if (rc) {
            usb_elapsed();
            fprintf(stderr, "热插拔回调注册失败: %s；使用轮询\n", libusb_error_name(rc));
            usb_watch_stop(ctx, watch);
            return 0;
        }
        ++watch->registered;
    }
    return 1;
}
/* Wake on a relevant notification or a bounded retry deadline.
 * A driver may not be ready yet when its arrival is reported. */
static int usb_watch_wait(libusb_context *ctx, struct usb_watch *watch, unsigned ms) {
    uint64_t start = usb_clock_ms();
    for (;;) {
        if (watch->changed) {
            watch->changed = 0;
            usb_elapsed();
            fputs("收到 RK3588 热插拔事件，立即检查设备\n", stderr);
            return 0;
        }
        uint64_t now = usb_clock_ms();
        uint64_t elapsed = now >= start ? now - start : 0;
        if (elapsed >= ms)
            return 0;
        unsigned left = ms - (unsigned)elapsed;
        struct timeval tv = {(long)(left / 1000u), (long)(left % 1000u) * 1000L};
        int rc = libusb_handle_events_timeout_completed(ctx, &tv, NULL);
        if (rc && rc != LIBUSB_ERROR_INTERRUPTED) {
            usb_elapsed();
            fprintf(stderr, "USB 事件等待失败: %s；降级为轮询\n", libusb_error_name(rc));
            return -1;
        }
        /* Avoid depending on a working clock for an event timeout. */
        if (!start && !usb_clock_ms() && !watch->changed)
            return 0;
    }
}
/* Register before the initial scan so arrivals between scan and wait are
 * not lost. Always re-scan before opening: preserve the single-board guard.
 * Hotplug mode uses a 1s fallback scan, or 200ms if opening needs a retry. */
static int find_stage(libusb_context *ctx, int stage, unsigned seconds,
                      libusb_device_handle **handle) {
    struct usb_watch watch = {0};
    uint64_t start = usb_clock_ms(), last_report = start;
    unsigned scans = 0;
    int result = -1;
    int event_mode = usb_watch_start(ctx, &watch);
#ifdef _WIN32
    /* libusb 1.0.30 Windows hotplug builds return a cached device list.
     * Repeated list calls do not force enumeration (upstream #1920).
     * The supported WSL cross-build uses the non-hotplug backend. */
    if (libusb_has_capability(LIBUSB_CAP_HAS_HOTPLUG)) {
        usb_elapsed();
        fputs("警告：当前 Windows libusb 使用热插拔缓存，可能漏掉设备切换。"
              "建议使用 tools/build-libusb-win.sh 重建轮询版。\n", stderr);
    }
#endif
    usb_elapsed();
    fprintf(stderr, "等待 %s（%u 秒，%s）\n", usb_stage_name(stage), seconds,
            event_mode ? "热插拔事件 + 兜底扫描" : "200ms 轮询");
    for (;;) {
        libusb_device **list = NULL, *found = NULL;
        ssize_t n = libusb_get_device_list(ctx, &list);
        unsigned targets = 0;
        if (n < 0) {
            usb_elapsed();
            fprintf(stderr, "扫描失败: %s\n", libusb_error_name((int)n));
            goto done;
        }
        uint64_t now = usb_clock_ms();
        int report = !scans || (now >= last_report && now - last_report >= 1000u) ||
                     (!now && scans % 5u == 0u);
        ++scans;
        if (report)
            last_report = now;
        for (ssize_t i = 0; i < n; ++i) {
            struct libusb_device_descriptor d;
            if (libusb_get_device_descriptor(list[i], &d))
                continue;
            int match = stage_matches(stage, &d);
            if (!related_device(&d))
                continue;
            if (report && !match) {
                usb_elapsed();
                fprintf(stderr, "等待切换：当前设备 %04x:%04x USB=%04x DEV=%04x\n",
                        (unsigned)d.idVendor, (unsigned)d.idProduct,
                        (unsigned)d.bcdUSB, (unsigned)d.bcdDevice);
            }
            ++targets;
            if (match)
                found = list[i];
        }
        int rc = -1;
        int retry_open = targets == 1 && found != NULL;
        if (retry_open) {
            if (report) {
                usb_elapsed();
                fprintf(stderr, "发现 %s，打开 %03u:%03u...\n", usb_stage_name(stage),
                        libusb_get_bus_number(found), libusb_get_device_address(found));
            }
            rc = libusb_open(found, handle);
            if (!rc || report) {
                usb_elapsed();
                if (rc)
                    fprintf(stderr, "打开失败: %s\n", libusb_error_name(rc));
                else
                    fputs("打开成功\n", stderr);
            }
        } else if (report && targets <= 1) {
            usb_elapsed();
            fputs(targets ? "等待目标阶段...\n" : "等待目标设备枚举...\n", stderr);
        }
        libusb_free_device_list(list, 1);
        if (targets > 1) {
            usb_elapsed();
            fputs("检测到多个相关 USB 设备，拒绝继续。\n", stderr);
            goto done;
        }
        if (!rc) {
            result = 0;
            goto done;
        }
        now = usb_clock_ms();
        uint64_t elapsed = now >= start ? now - start : 0;
        uint64_t budget = (uint64_t)seconds * 1000u;
        if (elapsed >= budget || (!start && !now && (uint64_t)scans > (uint64_t)seconds * 5u))
            break;
        if (event_mode) {
            unsigned wait_ms = retry_open ? 200u : 1000u;
            if (budget - elapsed < wait_ms)
                wait_ms = (unsigned)(budget - elapsed);
            if (usb_watch_wait(ctx, &watch, wait_ms)) {
                usb_watch_stop(ctx, &watch);
                event_mode = 0;
            }
        } else {
            wait_200ms();
        }
    }
    usb_elapsed();
#ifdef _WIN32
    fprintf(stderr, "等待 %s 超时；检查串口、Windows 设备管理器及 USB 驱动。\n", usb_stage_name(stage));
#else
    fprintf(stderr, "等待 %s 超时；检查串口和 lsusb（WSL 下检查 usbipd）。\n", usb_stage_name(stage));
#endif
done:
    usb_watch_stop(ctx, &watch);
    return result;
}
static int control_exact(libusb_device_handle *dev, uint8_t type, uint8_t request, uint16_t value,
                         uint16_t index, unsigned char *data, uint16_t len) {
    int rc = libusb_control_transfer(dev, type, request, value, index, data, len, 5000);
    if (rc != (int)len) {
        fprintf(stderr, "EP0 %02x 失败：%d/%u\n", request, rc, len);
        return -1;
    }
    return 0;
}
static int command_loader(libusb_context *ctx, libusb_device_handle **dev, unsigned seconds) {
    unsigned char sig[8];
    if (find_stage(ctx, 1, seconds, dev))
        return -1;
    usb_elapsed();
    fputs("检查 SRAM Loader EP0 签名...\n", stderr);
    if (control_exact(*dev, 0xc0, 0x51, 0, 0, sig, sizeof sig) ||
        memcmp(sig, "DDRUSBN2", sizeof sig)) {
        fputs("统一 Loader V2 签名不符。\n", stderr);
        libusb_close(*dev);
        *dev = NULL;
        return -1;
    }
    usb_elapsed();
    fputs("EP0 签名 DDRUSBN2 确认成功\n", stderr);
    return 0;
}
static int direct_boot(libusb_context *ctx, const char *first) {
    static unsigned char a[524288u + 2u];
    unsigned alen;
    if (raw_image_limit(first, a, &alen, 0, 524288u))
        return -1;
    uint16_t crc = crc16(a, alen);
    a[alen] = (unsigned char)(crc >> 8);
    a[alen + 1] = (unsigned char)crc;
    usb_elapsed();
    fprintf(stderr, "镜像检查完成，CRC16=%04x，等待 MaskROM\n", (unsigned)crc);
    libusb_device_handle *dev = NULL;
    if (find_stage(ctx, 0, 3, &dev))
        return -1;
    usb_elapsed();
    fprintf(stderr, "发送 Loader: %.2f KB\n", alen / 1024.0);
    for (unsigned off = 0; off < alen + 2;) {
        unsigned n = alen + 2 - off > 4096 ? 4096 : alen + 2 - off;
        int rc = libusb_control_transfer(dev, 0x40, 0x0c, 0, 0x471, a + off, (uint16_t)n, 5000);
        if (rc != (int)n) {
            if (rc < 0 && off + n == alen + 2) {
                usb_elapsed();
                fputs("警告：末包状态未确认，不重发。\n", stderr);
            } else {
                fprintf(stderr, "BootROM 下载失败: offset=%u len=%u rc=%d (%s)\n", off, n, rc,
                        rc < 0 ? libusb_error_name(rc) : "short transfer");
                libusb_close(dev);
                return -1;
            }
        }
        off += n;
        download_progress("BootROM", off, alen + 2u);
    }
    libusb_close(dev);
    usb_elapsed();
    fputs("BootROM 下载完成。\n", stderr);
    return 0;
}
static int loader_run(libusb_context *ctx, const char *path) {
    static unsigned char image[LM_DDR_IMAGE_MAX];
    unsigned len = 0;
    libusb_device_handle *dev = NULL;
    if (path && raw_image_limit(path, image, &len, 1, sizeof image))
        return -1;
    if (command_loader(ctx, &dev, 3))
        return -1;
    int rc = -1;
    if (!path) {
        rc = control_exact(dev, 0x40, 0x55, 0, 0, NULL, 0);
    } else {
        if (control_exact(dev, 0x40, 0x52, (uint16_t)(len / 512u), 0, NULL, 0))
            goto done;
        usb_elapsed();
        fprintf(stderr, "发送 OS: %.2f KB\n", len / 1024.0);
        for (unsigned off = 0; off < len; off += 512u) {
            if (control_exact(dev, 0x40, 0x53, (uint16_t)(off / 512u), 0, image + off, 512))
                goto done;
            download_progress("OS", off + 512u, len);
        }
        uint32_t c = crc32(image, len);
        rc = control_exact(dev, 0x40, 0x54, (uint16_t)c, (uint16_t)(c >> 16), NULL, 0);
    }
done:
    libusb_close(dev);
    if (rc)
        return -1;
    usb_elapsed();
    fputs(path ? "OS 下载完成。\n" : "eMMC 启动命令发送完成。\n", stderr);
    return 0;
}
/* Protocol extension: stage/verify without execute, then explicit image preflight.
 * Each write is a separate host request. Never retry an uncertain write. */
static int loader_stage_command(libusb_context *ctx,const char *path,unsigned kind,int write) {
    static unsigned char image[LF_IDB_MAX > LF_OS_MAX ? LF_IDB_MAX : LF_OS_MAX];
    unsigned len=0;
    unsigned limit=kind==LF_LOADER?LF_IDB_MAX:kind==LF_OS?LF_OS_MAX:LM_DDR_IMAGE_MAX;
    if(raw_image_limit(path,image,&len,kind==0,limit))return -1;
    if(kind && !lf_image_valid(kind,image,len)){
        fputs("镜像格式、长度或摘要不正确；拒绝上传。\n",stderr);
        return -1;
    }
    libusb_device_handle *dev=NULL;
    if(command_loader(ctx,&dev,3))return -1;
    int rc=-1;
    unsigned char caps[8];
    if(control_exact(dev,0xc0,0x58,0,0,caps,sizeof caps)||le32(caps)!=LF_CAPS){
        fputs("Loader 未支持固化/CRC 预检扩展。\n",stderr);goto end;
    }
    if(write && le32(caps+4)!=1u){
        fputs("旧版 Loader 不支持固化；请更新固件。\n",stderr);goto end;
    }
    if(control_exact(dev,0x40,0x52,(uint16_t)(len/512u),0,NULL,0))goto end;
    for(unsigned off=0;off<len;off+=512u)
        if(control_exact(dev,0x40,0x53,(uint16_t)(off/512u),0,image+off,512))goto end;
    uint32_t crc=crc32(image,len);
    if(control_exact(dev,0x40,0x56,(uint16_t)crc,(uint16_t)(crc>>16),NULL,0))goto end;
    printf("RAM CRC32 PASS: %u bytes, %08x; not executed.\n",len,(unsigned)crc);
    if(!kind){rc=0;goto end;}
    if(libusb_control_transfer(dev,0x40,0x57,(uint16_t)kind,0,NULL,0,30000)!=0){
        fputs("eMMC preflight failed; check UART. No write requested.\n",stderr);goto end;
    }
    printf("eMMC preflight PASS: LBA %u..%u; %s.\n",
           kind==LF_LOADER?LF_IDB_LBA:LF_OS_LBA,
           (kind==LF_LOADER?LF_IDB_LBA:LF_OS_LBA)+len/512u-1u,
           write ? "writing next" : "check only, no writes");
    if(!write){rc=0;goto end;}
    for(unsigned step=0;step<len/512u;++step){
        if(control_exact(dev,0x40,0x59,(uint16_t)step,LF_CONFIRM,NULL,0)){
            fprintf(stderr,"Write/verify failed or unconfirmed at step %u; do not retry.\n",step);
            goto end;
        }
        if((step+1u)%32u==0||step+1u==len/512u)
            printf("Write/readback verified: %u/%u sectors\n",step+1u,len/512u);
    }
    puts("FLASH readback PASS; header committed. Cold boot still needs board test.");
    rc=0;
end:
    libusb_close(dev);
    return rc;
}
static int identify(struct link *l) {
    unsigned char id[5], info[11];
    if (command(l, 0x01, 1, id, sizeof id, 0, 0, 6) || memcmp(id, "EMMC", 4) ||
        command(l, 0x1a, 1, info, sizeof info, 0, 0, 6)) {
        fprintf(stderr, "无法确认 eMMC 类型和容量。\n");
        return -1;
    }
    l->capacity = le32(info);
    l->group = (unsigned)info[4] | (unsigned)info[5] << 8;
    return l->capacity ? 0 : -1;
}
static int bounds(uint32_t capacity, uint32_t lba, uint32_t count) {
    return count && lba < capacity && count <= capacity - lba;
}
static int number(const char *s, uint32_t *out) {
    char *end;
    if (!s[0] || s[0] < '0' || s[0] > '9')
        return -1;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 0);
    if (errno || *end || v > UINT32_MAX)
        return -1;
    *out = (uint32_t)v;
    return 0;
}
/* Explicit wait never sends a protocol request or modifies storage. */
static int wait_stage_arg(const char *s) {
    if (!strcmp(s, "maskrom") || !strcmp(s, "MASKROM")) return 0;
    if (!strcmp(s, "loader") || !strcmp(s, "LOADER")) return 1;
    if (!strcmp(s, "os") || !strcmp(s, "OS")) return 2;
    if (!strcmp(s, "any") || !strcmp(s, "ANY")) return 4;
    return -1;
}
static int wait_args(int argc, char **argv, int *stage, uint32_t *seconds) {
    *stage = 4;
    *seconds = 60;
    if (argc == 2)
        return 0;
    if (argc < 2 || argc > 4)
        return -1;
    *stage = wait_stage_arg(argv[2]);
    if (*stage < 0)
        return -1;
    if (argc == 4 && (number(argv[3], seconds) || !*seconds))
        return -1;
    return 0;
}
static int wait_device(libusb_context *ctx, int stage, unsigned seconds) {
    libusb_device_handle *dev = NULL;
    if (find_stage(ctx, stage, seconds, &dev))
        return -1;
    libusb_device *device = libusb_get_device(dev);
    struct libusb_device_descriptor d;
    int rc = libusb_get_device_descriptor(device, &d);
    if (!rc)
        printf("%03u:%03u %04x:%04x %s\n", libusb_get_bus_number(device),
               libusb_get_device_address(device), d.idVendor, d.idProduct, device_mode(&d));
    libusb_close(dev);
    return rc;
}
static void progress(uint32_t done, uint32_t total) {
    if (done == total || !(done % 2048u)) {
        fprintf(stderr, "\r%" PRIu32 "/%" PRIu32 " 扇区 (%.1f%%)", done, total,
                100.0 * done / total);
        if (done == total)
            fputc('\n', stderr);
    }
}
static int read_range(struct link *l, uint32_t lba, uint32_t count, const char *file, int zero) {
    unsigned char buf[MAX_RW * SECTOR];
    if (!bounds(l->capacity, lba, count))
        return -1;
    FILE *f = zero ? NULL : file_open(file, "wbx");
    if (!zero && !f) {
        perror(file);
        return -1;
    }
    int rc = 0;
    for (uint32_t done = 0; done < count;) {
        unsigned n = count - done > MAX_RW ? MAX_RW : count - done;
        if (command(l, 0x14, 1, buf, n * SECTOR, lba + done, n, 10)) {
            rc = -1;
            break;
        }
        if (zero) {
            for (unsigned j = 0; j < n * SECTOR; ++j) {
                if (buf[j]) {
                    fprintf(stderr, "\n非零数据：LBA %" PRIu32 " 字节 %u\n",
                            lba + done + j / SECTOR, j % SECTOR);
                    rc = -1;
                    break;
                }
            }
            if (rc)
                break;
        } else if (fwrite(buf, SECTOR, n, f) != n) {
            rc = -1;
            break;
        }
        done += n;
        progress(done, count);
    }
    if (f && fclose(f))
        rc = -1;
    if (!rc && zero)
        puts("ZERO PASS");
    return rc;
}
/* The new write span may exceed the legacy reserved slot. Never silently
 * expand it: explicit operator confirmation and backup of all affected sectors. */
static int update_loader(struct link *l, const char *path, const char *backup, int expand) {
    unsigned char verify[MAX_RW * SECTOR], hdr[512] = {0}, args[12];
    unsigned len, upload, boot;
    uint32_t snap[32];
    if (snapshot(l, snap) || image_limits(snap, &upload, &boot))
        return -1;
    if (snap[25] != 0x31445055u || !snap[2] || snap[5]) {
        fputs("当前 Loader 不支持自更新，或存储/显示状态不允许。\n", stderr);
        return -1;
    }
    unsigned char *image = read_code472(path, boot, &len);
    if (!image)
        return -1;
    int rc = -1;
    const uint32_t slot = LM_LOADER_SLOT_LBA;
    uint32_t span = 1u + len / SECTOR, old_span = 1u + LM_LOADER_LEGACY_MAX / SECTOR;
    if (command(l, 0x14, 1, verify, SECTOR, slot, 1, 10))
        goto done;
    uint32_t old_size = le32(verify + 8);
    if (le32(verify) == 0x31424c52u && le32(verify + 4) == 1u && old_size >= SECTOR &&
        old_size <= LM_DDR_IMAGE_MAX && !(old_size % SECTOR) && le32(verify + 16) == 0xd5034fdfu &&
        le32(verify + 20) == crc32(verify, 20) && 1u + old_size / SECTOR > old_span)
        old_span = 1u + old_size / SECTOR;
    if (span > old_span && !expand) {
        fprintf(stderr,
                "新镜像扩大启动槽至 LBA %u..%u；必须先确认该范围已预留，再使用 "
                "--expand-slot。未写入。\n",
                slot, slot + span - 1u);
        goto done;
    }
    if (span < old_span)
        span = old_span;
    if (span > LM_LOADER_SLOT_END - slot || !bounds(l->capacity, slot, span) ||
        read_range(l, slot, span, backup, 0))
        goto done;
    printf("原启动槽备份: %s (LBA %u..%u)\n", backup, slot, slot + span - 1u);
    if (upload_verified(l, image, len))
        goto done;
    uint32_t crc = crc32(image, len);
    put32(args, 0x31445055u);
    put32(args + 4, len);
    put32(args + 8, crc);
    l->timeout_override = 60000u + (len / SECTOR) * 20u;
    int status = command_args(l, 0xdf, 0, NULL, 0, 0, 0, 16, args, 12);
    l->timeout_override = 0;
    if (status) {
        fputs("更新未确认；不要重启或重试，保留备份并检查 UART。\n", stderr);
        goto done;
    }
    put32(hdr, 0x31424c52u);
    put32(hdr + 4, 1u);
    put32(hdr + 8, len);
    put32(hdr + 12, crc);
    put32(hdr + 16, 0xd5034fdfu);
    put32(hdr + 20, crc32(hdr, 20));
    if (command(l, 0x14, 1, verify, SECTOR, slot, 1, 10) || memcmp(hdr, verify, SECTOR))
        goto mismatch;
    for (unsigned off = 0; off < len;) {
        unsigned n = len - off > sizeof verify ? sizeof verify : len - off;
        if (command(l, 0x14, 1, verify, n, slot + 1u + off / SECTOR, n / SECTOR, 10) ||
            memcmp(image + off, verify, n))
            goto mismatch;
        off += n;
    }
    puts("LOADER UPDATE + READBACK PASS；单独重启验证新镜像。");
    rc = 0;
    goto done;
mismatch:
    fputs("独立镜像读回失败；不要重启，使用 MaskROM 恢复。\n", stderr);
done:
    free(image);
    return rc;
}
static int write_range(struct link *l, uint32_t lba, const char *file) {
    unsigned char buf[MAX_RW * SECTOR], verify[MAX_RW * SECTOR];
    FILE *f = file_open(file, "rb");
    if (!f) {
        perror(file);
        return -1;
    }
    int rc = -1;
    if (file_seek(f, 0, SEEK_END))
        goto end;
    file_offset_t bytes = file_tell(f);
    if (bytes <= 0 || bytes % SECTOR || (uint64_t)bytes / SECTOR > UINT32_MAX ||
        file_seek(f, 0, SEEK_SET))
        goto end;
    uint32_t count = (uint32_t)((uint64_t)bytes / SECTOR);
    if (!bounds(l->capacity, lba, count))
        goto end;
    for (uint32_t done = 0; done < count;) {
        unsigned n = count - done > MAX_RW ? MAX_RW : count - done;
        if (fread(buf, SECTOR, n, f) != n ||
            command(l, 0x15, 0, buf, n * SECTOR, lba + done, n, 10) ||
            command(l, 0x14, 1, verify, n * SECTOR, lba + done, n, 10) ||
            memcmp(buf, verify, n * SECTOR)) {
            fprintf(stderr, "\n写入/读回失败：LBA %" PRIu32 "\n", lba + done);
            goto end;
        }
        done += n;
        progress(done, count);
    }
    puts("WRITE + READBACK PASS");
    rc = 0;
end:
    fclose(f);
    return rc;
}
static int erase_range(struct link *l, uint32_t lba, uint32_t count) {
    unsigned g = l->group;
    if (!g || g > 65535u || !bounds(l->capacity, lba, count) || lba % g || count % g) {
        fputs("Erase requires known group geometry and aligned LBA/count.\n", stderr);
        return -1;
    }
    for (uint32_t done = 0; done < count;) {
        unsigned n = g; /* one physical group per request, bounded busy timeout */
        if (command(l, 0x25, 0, NULL, 0, lba + done, n, 10)) {
            fprintf(stderr, "\n擦除失败：LBA %" PRIu32 "\n", lba + done);
            return -1;
        }
        done += n;
        progress(done, count);
    }
    puts("ERASE COMMAND PASS");
    return 0;
}
/* OS-side firmware installer: use normal verified Bulk write/read, with
 * the same image validation and header-last ordering as SRAM flash. */
static int os_flash_image(struct link *l, const char *path, unsigned kind, int write) {
    static unsigned char image[LF_IDB_MAX > LF_OS_MAX ? LF_IDB_MAX : LF_OS_MAX];
    unsigned char verify[MAX_RW * SECTOR];
    unsigned len = 0, limit = kind == LF_LOADER ? LF_IDB_MAX : LF_OS_MAX;
    uint32_t lba = kind == LF_LOADER ? LF_IDB_LBA : LF_OS_LBA;
    if (raw_image_limit(path, image, &len, 0, limit) || !lf_image_valid(kind, image, len)) {
        fputs("Invalid firmware image.\n", stderr);
        return -1;
    }
    unsigned count = len / SECTOR;
    if (!bounds(l->capacity, lba, count) ||
        command(l, 0x14, 1, verify, SECTOR, lba, 1, 10) ||
        command(l, 0x14, 1, verify, SECTOR, lba + count - 1u, 1, 10))
        return -1;
    printf("eMMC preflight PASS: LBA %u..%u; %s.\n",
           (unsigned)lba, (unsigned)(lba + count - 1u),
           write ? "writing next" : "check only, no writes");
    if (!write)
        return 0;
    for (unsigned step = 0; step < count;) {
        unsigned index = lf_sector_order(kind, count, step);
        if (index >= count)
            return -1;
        unsigned n = 1;
        while (n < MAX_RW && step + n < count &&
               lf_sector_order(kind, count, step + n) == index + n)
            ++n;
        unsigned char *data = image + index * SECTOR;
        if (command(l, 0x15, 0, data, n * SECTOR, lba + index, n, 10) ||
            command(l, 0x14, 1, verify, n * SECTOR, lba + index, n, 10) ||
            memcmp(data, verify, n * SECTOR)) {
            fprintf(stderr, "Firmware write/readback failed at LBA %u; do not retry.\n",
                    (unsigned)(lba + index));
            return -1;
        }
        step += n;
        progress(step, count);
    }
    puts("FLASH readback PASS; header committed. Cold boot still needs board test.");
    return 0;
}

static int flash_image(libusb_context *ctx, struct link *l, const char *path,
                       unsigned kind, int write) {
    libusb_device_handle *dev = NULL;
    struct libusb_device_descriptor d;
    if (find_stage(ctx, 3, 3, &dev))
        return -1;
    int rc = libusb_get_device_descriptor(libusb_get_device(dev), &d);
    libusb_close(dev);
    if (rc)
        return -1;
    if (loader_device(&d))
        return loader_stage_command(ctx, path, kind, write);
    if (own_os(&d) && !open_loader(ctx, l) && !identify(l))
        return os_flash_image(l, path, kind, write);
    return -1;
}
/* Default flash is a write. Retain --yes for existing scripts;
 * only an explicit --check requests the old read-only behavior. */
static int flash_write_arg(int argc, char **argv) {
    if (argc == 3 || (argc == 4 && !strcmp(argv[3], "--yes")))
        return 1;
    if (argc == 4 && !strcmp(argv[3], "--check"))
        return 0;
    return -1;
}
static int selftest(void) {
    char *flash_default[] = {"rkboot", "flash-os", "os.img"};
    char *flash_yes[] = {"rkboot", "flash-os", "os.img", "--yes"};
    char *flash_check[] = {"rkboot", "flash-os", "os.img", "--check"};
    char *flash_bad[] = {"rkboot", "flash-os", "os.img", "--bad"};
    if (flash_write_arg(3, flash_default) != 1 ||
        flash_write_arg(4, flash_yes) != 1 ||
        flash_write_arg(4, flash_check) != 0 ||
        flash_write_arg(4, flash_bad) != -1 ||
        flash_write_arg(2, flash_default) != -1)
        return 1;
    struct libusb_device_descriptor d = {
        .idVendor = 0x2207, .idProduct = 0x350b, .bcdUSB = 0x0200, .bcdDevice = 0x0100
    };
    if (strcmp(device_mode(&d), "MASKROM") ||
        !stage_matches(0, &d) || !stage_matches(4, &d) || stage_matches(3, &d))
        return 1;
    d.bcdUSB = 0x0201;
    d.bcdDevice = 0x1101;
    if (strcmp(device_mode(&d), "UNKNOWN") || rom_device(&d) || own_os(&d))
        return 1;
    d.idVendor = RK_USB_DEV_VID;
    d.idProduct = RK_USB_OS_PID;
    if (strcmp(device_mode(&d), "OS") || !related_device(&d) ||
        !stage_matches(2, &d) || !stage_matches(3, &d) || !stage_matches(4, &d) ||
        stage_matches(1, &d))
        return 1;
    d.bcdDevice = 0x0900;
    if (strcmp(device_mode(&d), "UNKNOWN"))
        return 1;
    d.idProduct = RK_USB_LOADER_PID;
    d.bcdUSB = 0x0200;
    d.bcdDevice = 0x0100;
    if (strcmp(device_mode(&d), "LOADER") || !related_device(&d) ||
        !stage_matches(1, &d) || !stage_matches(3, &d) || !stage_matches(4, &d) ||
        stage_matches(2, &d))
        return 1;
    d.idProduct = 0x0447; /* obsolete loader ID */
    if (strcmp(device_mode(&d), "UNKNOWN") || related_device(&d) || stage_matches(4, &d))
        return 1;
    int stage;
    uint32_t seconds;
    char *wait_default[] = {"rkboot", "wait"};
    char *wait_os[] = {"rkboot", "wait", "OS", "10"};
    char *wait_bad[] = {"rkboot", "wait", "os", "0"};
    char *wait_unknown[] = {"rkboot", "wait", "unknown"};
    if (wait_args(2, wait_default, &stage, &seconds) || stage != 4 || seconds != 60 ||
        wait_args(4, wait_os, &stage, &seconds) || stage != 2 || seconds != 10 ||
        !wait_args(4, wait_bad, &stage, &seconds) ||
        !wait_args(3, wait_unknown, &stage, &seconds))
        return 1;
    unsigned char p[31];
    cbw_make(p, 0x12345678u, 0x25, 0, 0, 0x11223344u, 32768, 10);
    const unsigned char expect[31] = {0x55, 0x53, 0x42, 0x43, 0x78, 0x56, 0x34, 0x12, 0,    0,    0,
                                      0,    0,    0,    10,   0x25, 0,    0x11, 0x22, 0x33, 0x44, 0,
                                      0x80, 0,    0,    0,    0,    0,    0,    0,    0};
    uint32_t n = 0;
    const unsigned char check[] = "123456789";
    if (crc16(check, 9) != 0x29b1u || crc32(check, 9) != 0xcbf43926u)
        return 1;
    if (memcmp(p, expect, sizeof p) || !bounds(61472768, 61472640, 128) ||
        bounds(61472768, 61472640, 129) || bounds(61472768, 61472768, 1) || number("0x100", &n) ||
        n != 256 || !number("-1", &n) || !number("4294967296", &n))
        return 1;
    uint32_t snap[32] = {0};
    unsigned upload, boot;
    if (image_limits(snap, &upload, &boot) || upload != 65536u || boot != 65536u)
        return 1;
    snap[26] = 0x32445055u;
    snap[27] = LM_DDR_IMAGE_MAX;
    snap[28] = 65536u;
    if (image_limits(snap, &upload, &boot) || upload != LM_DDR_IMAGE_MAX || boot != 65536u)
        return 1;
    snap[28] = LM_DDR_IMAGE_MAX;
    if (image_limits(snap, &upload, &boot) || boot != upload)
        return 1;
    snap[28]++;
    if (!image_limits(snap, &upload, &boot))
        return 1;
    puts("RKBOOT MODEL PASS");
    return 0;
}
static void usage(void) {
    puts("rkboot ls | info | selftest\n"
         "rkboot wait [maskrom|loader|os|any] [秒，默认60]\n"
         "rkboot boot loader.bin\n"
         "rkboot run os.bin\n"
         "rkboot run-emmc\n"
         "rkboot verify-ram os.bin\n"
         "rkboot flash-loader loader.img [--check]\n"
         "rkboot flash-os os.img [--check]\n"
         "固化默认写入；--check 仅预检，--yes 兼容旧脚本。\n"
         "rkboot hotload CODE472.bin [--run]\n"
         "rkboot update-loader CODE472.bin 备份文件 --yes [--expand-slot]\n"
         "rkboot app APP.bin [--run]\n"
         "rkboot shell [命令]\n"
         "rkboot reboot\n"
         "rkboot mipi MIPI.bin [--run]\n"
         "rkboot read LBA 扇区数 输出文件\n"
         "rkboot verify-zero LBA 扇区数\n"
         "rkboot write LBA 原始镜像 --yes\n"
         "rkboot erase LBA 扇区数 --yes\n"
         "rkboot erase-all --yes\n"
         "地址单位为512字节扇区；OS 支持整个 eMMC 用户区读写擦除；固化支持 Loader / OS。");
}
static int rkboot_main(int argc, char **argv) {
    rkboot_started_ms = usb_clock_ms();
    if (argc < 2 || !strcmp(argv[1], "--help")) {
        usage();
        return argc < 2 ? 1 : 0;
    }
    if (argc == 2 && !strcmp(argv[1], "selftest"))
        return selftest();
    const char *op = argv[1];
    uint32_t lba = 0, count = 0;
    int mode = 0, wait_stage = 4;
    uint32_t wait_seconds = 60;
    if (!strcmp(op, "wait") && !wait_args(argc, argv, &wait_stage, &wait_seconds))
        mode = 18;
    else if (argc == 2 && !strcmp(op, "ls"))
        mode = 1;
    else if (argc == 2 && !strcmp(op, "info"))
        mode = 2;
    else if (argc == 5 && !strcmp(op, "read") && !number(argv[2], &lba) && !number(argv[3], &count))
        mode = 3;
    else if (argc == 4 && !strcmp(op, "verify-zero") && !number(argv[2], &lba) &&
             !number(argv[3], &count))
        mode = 4;
    else if (argc == 5 && !strcmp(op, "write") && !number(argv[2], &lba) &&
             !strcmp(argv[4], "--yes"))
        mode = 5;
    else if (argc == 5 && !strcmp(op, "erase") && !number(argv[2], &lba) &&
             !number(argv[3], &count) && !strcmp(argv[4], "--yes"))
        mode = 6;
    else if (argc == 3 && !strcmp(op, "erase-all") && !strcmp(argv[2], "--yes"))
        mode = 7;
    else if (argc == 3 && !strcmp(op, "boot"))
        mode = 8;
    else if ((argc == 3 && !strcmp(op, "run")) || (argc == 2 && !strcmp(op, "run-emmc")))
        mode = 15;
    else if (argc == 3 && !strcmp(op,"verify-ram"))
        mode = 16;
    else if ((!strcmp(op,"flash-loader") || !strcmp(op,"flash-os")) &&
             flash_write_arg(argc, argv) >= 0)
        mode = 17;
    else if ((argc == 3 || (argc == 4 && !strcmp(argv[3], "--run"))) && !strcmp(op, "hotload"))
        mode = 9;
    else if ((argc == 3 || (argc == 4 && !strcmp(argv[3], "--run"))) && !strcmp(op, "app"))
        mode = 10;
    else if (argc >= 2 && argc <= 4 && !strcmp(op, "shell"))
        mode = 11;
    else if ((argc == 3 || (argc == 4 && !strcmp(argv[3], "--run"))) && !strcmp(op, "mipi"))
        mode = 12;
    else if (argc == 2 && !strcmp(op, "reboot"))
        mode = 13;
    else if ((argc == 5 || (argc == 6 && !strcmp(argv[5], "--expand-slot"))) &&
             !strcmp(op, "update-loader") && !strcmp(argv[4], "--yes"))
        mode = 14;
    if (!mode) {
        usage();
        return 1;
    }
    libusb_context *ctx = NULL;
    if (mode == 8) {
        usb_elapsed();
        fputs("libusb_init...\n", stderr);
    }
    int usb_init_rc = libusb_init(&ctx);
    if (usb_init_rc) {
        fprintf(stderr, "libusb 初始化失败: %s\n", libusb_error_name(usb_init_rc));
        return 1;
    }
    if (mode == 8) {
        usb_elapsed();
        fputs("libusb_init OK\n", stderr);
    }
    struct link l = {0};
    int rc = -1;
    if (mode == 1)
        rc = list_devices(ctx);
    else if (mode == 18)
        rc = wait_device(ctx, wait_stage, wait_seconds);
    else if (mode == 8)
        rc = direct_boot(ctx, argv[2]);
    else if (mode == 15)
        rc = loader_run(ctx, argc == 3 ? argv[2] : NULL);
    else if (mode == 16)
        rc = loader_stage_command(ctx, argv[2], 0, 0);
    else if (mode == 17)
        rc = flash_image(ctx, &l, argv[2], !strcmp(op,"flash-loader") ? LF_LOADER : LF_OS, flash_write_arg(argc, argv));
    else if (mode == 9) {
        if (!open_loader(ctx, &l))
            rc = hotload(&l, argv[2], argc == 4);
    } else if (mode == 10 || mode == 12) {
        if (!open_loader(ctx, &l)) {
            if (mode == 12) {
                unsigned char image[65536];
                unsigned len;
                if (!raw_image(argv[2], image, &len, 0) && len >= 20 && le32(image + 12) == 1)
                    rc = app_upload(&l, argv[2], argc == 4);
            } else
                rc = app_upload(&l, argv[2], argc == 4);
        }
    } else if (mode == 13) {
        if (!open_loader(ctx, &l))
            rc = reboot_board(&l);
    } else if (mode == 11) {
        if (!open_loader(ctx, &l)) {
            char cmd[128];
            if (argc == 2)
                rc = shell_loop(&l);
            else if (argc == 3)
                rc = shell_command(&l, argv[2]);
            else {
                int n = snprintf(cmd, sizeof cmd, "%s %s", argv[2], argv[3]);
                if (n >= 0 && (size_t)n < sizeof cmd)
                    rc = shell_command(&l, cmd);
            }
        }
    } else if (!open_loader(ctx, &l) && !identify(&l)) {
        if (mode == 2) {
            printf("OS / eMMC 用户区\n容量：%" PRIu32
                   " 扇区 (%.2f GiB)\n擦除组：%u 扇区\n",
                   l.capacity, (double)l.capacity / 2097152.0, l.group);
            rc = 0;
        } else if (mode == 3)
            rc = read_range(&l, lba, count, argv[4], 0);
        else if (mode == 4)
            rc = read_range(&l, lba, count, NULL, 1);
        else if (mode == 5)
            rc = write_range(&l, lba, argv[3]);
        else if (mode == 6)
            rc = erase_range(&l, lba, count);
        else if (mode == 7)
            rc = erase_range(&l, 0, l.capacity);
        else if (mode == 14)
            rc = update_loader(&l, argv[2], argv[3], argc == 6);
    }
    if (l.dev) {
        libusb_release_interface(l.dev, 0);
        libusb_close(l.dev);
    }
    libusb_exit(ctx);
    if (rc && mode != 18)
        fputs("\n操作失败或范围/参数不合法；不自动重试。部分数据可能已改变。\n", stderr);
    return rc ? 1 : 0;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **wide) {
    SetConsoleOutputCP(CP_UTF8);
    char **argv = calloc((size_t)argc + 1, sizeof *argv);
    if (!argv)
        return 1;
    int rc = 1;
    for (int i = 0; i < argc; ++i) {
        int n =
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, NULL, 0, NULL, NULL);
        if (!n || !(argv[i] = malloc((size_t)n)) ||
            !WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide[i], -1, argv[i], n, NULL,
                                 NULL))
            goto done;
    }
    rc = rkboot_main(argc, argv);
done:
    for (int i = 0; i < argc; ++i)
        free(argv[i]);
    free(argv);
    return rc;
}
#else
int main(int argc, char **argv) {
    return rkboot_main(argc, argv);
}
#endif
