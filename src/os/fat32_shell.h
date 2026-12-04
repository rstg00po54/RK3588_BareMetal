/* DDR resident UART shell adapter. Filesystem never writes media.
 * Included after shell_usb_busy and same; no extra DMA buffers. */
#include "fat32_ro.h"

static uint32_t fs_start, fs_span;
static struct fat32_volume fs_volume;

static int fs_read(void *ctx, uint32_t lba, uint8_t *data) {
    (void)ctx;
    if (!storage_ready || lba < fs_start || lba - fs_start >= fs_span)
        return -1;
    if (emmc_probe_read_lba(lba, data)) {
        storage_ready = 0;
        return -1;
    }
    return 0;
}
static int fs_prefix(const char *s, const char *prefix) {
    while (*prefix && *s == *prefix) {
        ++s;
        ++prefix;
    }
    return !*prefix;
}
static int fs_number(const char **s, uint32_t *out) {
    uint32_t n = 0;
    const char *p = *s;
    if (*p < '0' || *p > '9')
        return -1;
    while (*p >= '0' && *p <= '9') {
        unsigned d = (unsigned)(*p - '0');
        if (n > (UINT32_MAX - d) / 10u)
            return -1;
        n = n * 10u + d;
        ++p;
    }
    *s = p;
    *out = n;
    return 0;
}
static int fs_available(void) {
    if (!storage_ready || !hot_cpu_ok() || shell_usb_busy() || hot_state == 1 || hot_jump ||
        app_pending || reboot_pending || usb_probe_pending || usb_probe_deadline) {
        raw_text("FAT32: storage unavailable or busy\r\n");
        return 0;
    }
    return 1;
}
static void fs_result(int rc) {
    switch (rc) {
        case FAT32_OK:
            raw_text("FAT32 OK\r\n");
            break;
        case FAT32_IO:
            raw_text("FAT32 I/O error\r\n");
            break;
        case FAT32_INVALID:
            raw_text("FAT32 invalid volume or chain\r\n");
            break;
        case FAT32_LIMIT:
            raw_text("FAT32 traversal or size limit\r\n");
            break;
        default:
            raw_text("FAT32 file not found\r\n");
            break;
    }
}
static int fs_refresh(void) {
    if (!fs_span) {
        raw_text("FAT32: mount <LBA> <sectors> first\r\n");
        return 0;
    }
    int rc = fat32_mount(&fs_volume, fs_read, 0, fs_start, fs_span);
    if (rc) {
        fs_span = 0;
        fs_result(rc);
        return 0;
    }
    return 1;
}
static int fs_list(void *ctx, const struct fat32_entry *e) {
    (void)ctx;
    raw_text(e->name);
    if (e->attr & 0x10u)
        raw_text(" <DIR>\r\n");
    else
        dec("  ", e->size, " bytes");
    return 0;
}
static char fs_upper(char c) {
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}
static int fs_name_equal(const char *a, const char *b) {
    while (*a && fs_upper(*a) == fs_upper(*b)) {
        ++a;
        ++b;
    }
    return !*a && !*b;
}
struct fs_lookup {
    const char *name;
    struct fat32_entry entry;
    unsigned found;
};
static int fs_find(void *ctx, const struct fat32_entry *e) {
    struct fs_lookup *f = ctx;
    if (!fs_name_equal(f->name, e->name))
        return 0;
    f->entry = *e;
    f->found = 1;
    return 1;
}
static int fs_print(void *ctx, const uint8_t *data, unsigned n) {
    (void)ctx;
    /* Never emit terminal escape sequences from untrusted disk content. */
    for (unsigned i = 0; i < n; ++i) {
        unsigned c = data[i];
        if (c == '\r')
            continue;
        if (c == '\n')
            raw_text("\r\n");
        else
            put(c >= 32 && c <= 126 ? (char)c : '.');
    }
    return 0;
}
/* Load only trusted DAP1 normal applications, never arbitrary raw binaries.
 * Invalidate the old slot before copying; do not publish a partially read file.
 * CRC is a RAM integrity check, not signature verification. */
struct fs_app_copy {
    uintptr_t base;
    unsigned used, size;
};
static int fs_copy_app(void *ctx, const uint8_t *data, unsigned n) {
    struct fs_app_copy *f = ctx;
    if (f->used > f->size || n > f->size - f->used)
        return -1;
    volatile uint8_t *dst = (volatile uint8_t *)(f->base + f->used);
    for (unsigned i = 0; i < n; ++i)
        dst[i] = data[i];
    f->used += n;
    return 0;
}
static int fs_load_app(const char *name) {
    struct fs_lookup f = {.name = name};
    int rc = fat32_root(&fs_volume, 32, fs_find, &f);
    if (rc)
        return rc;
    if (!f.found)
        return FAT32_NOT_FOUND;
    if ((f.entry.attr & 0x18u) || f.entry.size < 20u || (f.entry.size & 3u))
        return FAT32_INVALID;
    if (f.entry.size > DDR_APP_MAX)
        return FAT32_LIMIT;
    uintptr_t base = app_base(DDR_APP_NORMAL);
    if (!app_guard(base, DDR_APP_MAX))
        return FAT32_INVALID;
    apps[DDR_APP_NORMAL].size = 0;
    struct fs_app_copy copy = {.base = base, .size = f.entry.size};
    rc = fat32_read_file(&fs_volume, &f.entry, DDR_APP_MAX, fs_copy_app, &copy);
    barrier();
    if (rc)
        return rc;
    if (copy.used != copy.size || !app_guard(base, DDR_APP_MAX) ||
        !app_header(base, copy.size, DDR_APP_NORMAL))
        return FAT32_INVALID;
    apps[DDR_APP_NORMAL] = (struct app_slot){.size = copy.size, .crc = app_crc(base, copy.size)};
    raw_text("[app] loaded from FAT32; run app to execute trusted EL3 code\r\n");
    return FAT32_OK;
}
/* Returns 1 if the command is recognized. Re-read BPB every time, so
 * no cached disk metadata survives host changes between commands. */
static int fs_command(const char *s) {
    if (same(s, "umount")) {
        fs_span = 0;
        raw_text("FAT32 unmounted\r\n");
        return 1;
    }
    if (same(s, "mount") || fs_prefix(s, "mount ")) {
        uint32_t start, span;
        const char *p = s + 5;
        if (*p != ' ' || (++p, fs_number(&p, &start)) || *p != ' ' || (++p, fs_number(&p, &span)) ||
            *p || !span) {
            raw_text("usage: mount <LBA> <sectors> (decimal)\r\n");
            return 1;
        }
        if (!fs_available())
            return 1;
        const struct rk3588_mmc_card *card = emmc_probe_card();
        if (!card || start < 66560u || start >= card->sectors || span > card->sectors - start) {
            raw_text("FAT32: volume outside allowed data range\r\n");
            return 1;
        }
        fs_start = start;
        fs_span = span;
        if (fs_refresh()) {
            dec("FAT32 LBA: ", fs_start, "");
            dec("FAT32 sectors: ", fs_volume.total, "");
            dec("FAT32 sectors/cluster: ", fs_volume.spc, "");
            fs_result(FAT32_OK);
        }
        return 1;
    }
    if (same(s, "load") || fs_prefix(s, "load ")) {
        if (same(s, "load") || !s[5]) {
            raw_text("usage: load <trusted DAP1 8.3 file>\r\n");
            return 1;
        }
        if (fs_available() && fs_refresh())
            fs_result(fs_load_app(s + 5));
        return 1;
    }
    if (same(s, "ls") || same(s, "cat") || fs_prefix(s, "cat ")) {
        if (!fs_available() || !fs_refresh())
            return 1;
        if (same(s, "ls"))
            fs_result(fat32_root(&fs_volume, 32, fs_list, 0));
        else {
            if (same(s, "cat") || !s[4]) {
                raw_text("usage: cat <8.3 name>\r\n");
                return 1;
            }
            struct fs_lookup f = {.name = s + 4};
            int rc = fat32_root(&fs_volume, 32, fs_find, &f);
            if (!rc && !f.found)
                rc = FAT32_NOT_FOUND;
            if (!rc) {
                rc = fat32_read_file(&fs_volume, &f.entry, 4096, fs_print, 0);
                raw_text("\r\n");
            }
            fs_result(rc);
        }
        return 1;
    }
    return 0;
}
