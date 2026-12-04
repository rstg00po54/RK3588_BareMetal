#ifndef RK3588_FAT32_RO_H
#define RK3588_FAT32_RO_H

#include <stdint.h>

/* 只读 FAT32；调用者提供单扇区读接口。无堆、无设备写入、无隐式挂载。
 * 首版支持 512 字节扇区、根目录、8.3 短文件名，不解析 LFN。
 * 遍历预算耗尽返回 FAT32_LIMIT，防止损坏链表无限循环。 */
enum fat32_result {
    FAT32_OK = 0,
    FAT32_IO = -1,
    FAT32_INVALID = -2,
    FAT32_LIMIT = -3,
    FAT32_NOT_FOUND = -4
};
typedef int (*fat32_read_fn)(void *, uint32_t, uint8_t *);
typedef int (*fat32_emit_fn)(void *, const uint8_t *, unsigned);
struct fat32_volume {
    fat32_read_fn read;
    void *ctx;
    uint32_t start, total, fat, fat_sectors, data, clusters, root, spc;
    uint8_t sector[512];
};
struct fat32_entry {
    char name[13];
    uint32_t cluster, size;
    uint8_t attr;
};
typedef int (*fat32_visit_fn)(void *, const struct fat32_entry *);

static inline uint32_t fat32_le16(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}
static inline uint32_t fat32_le32(const uint8_t *p) {
    return fat32_le16(p) | fat32_le16(p + 2) << 16;
}
static inline int fat32_cluster_ok(const struct fat32_volume *v, uint32_t c) {
    return c >= 2u && c - 2u < v->clusters;
}
static inline int fat32_sector(struct fat32_volume *v, uint32_t relative) {
    if (relative >= v->total)
        return FAT32_INVALID;
    return v->read(v->ctx, v->start + relative, v->sector) ? FAT32_IO : FAT32_OK;
}

static inline int fat32_mount(struct fat32_volume *v, fat32_read_fn read, void *ctx, uint32_t start,
                              uint32_t available) {
    if (!v || !read || !available || (uint64_t)start + available > 0x100000000ull)
        return FAT32_INVALID;
    v->total = 0;
    if (read(ctx, start, v->sector))
        return FAT32_IO;
    const uint8_t *b = v->sector;
    uint32_t spc = b[13], reserved = fat32_le16(b + 14), fats = b[16];
    uint32_t total = fat32_le32(b + 32), fs = fat32_le32(b + 36);
    uint32_t flags = fat32_le16(b + 40), root = fat32_le32(b + 44);
    uint32_t active = flags & 0x80u ? flags & 15u : 0u;
    if (b[510] != 0x55 || b[511] != 0xaa || fat32_le16(b + 11) != 512 || !spc || spc > 128 ||
        (spc & (spc - 1)) || !reserved || !fats || fats > 2 || active >= fats ||
        fat32_le16(b + 17) || fat32_le16(b + 19) || fat32_le16(b + 22) || fat32_le16(b + 42) ||
        !total || total > available || !fs)
        return FAT32_INVALID;
    uint64_t data = (uint64_t)reserved + (uint64_t)fats * fs;
    if (data >= total)
        return FAT32_INVALID;
    uint32_t clusters = (total - (uint32_t)data) / spc;
    if (clusters < 65525u || clusters > 0x0fffffeeu ||
        (uint64_t)fs * 128u < (uint64_t)clusters + 2u || root < 2u || root - 2u >= clusters)
        return FAT32_INVALID;
    v->read = read;
    v->ctx = ctx;
    v->start = start;
    v->total = total;
    v->fat = reserved + active * fs;
    v->fat_sectors = fs;
    v->data = (uint32_t)data;
    v->clusters = clusters;
    v->root = root;
    v->spc = spc;
    return FAT32_OK;
}
static inline int fat32_next(struct fat32_volume *v, uint32_t c, uint32_t *next) {
    if (!fat32_cluster_ok(v, c) || c / 128u >= v->fat_sectors)
        return FAT32_INVALID;
    int rc = fat32_sector(v, v->fat + c / 128u);
    if (rc)
        return rc;
    uint32_t n = fat32_le32(v->sector + 4u * (c % 128u)) & 0x0fffffffu;
    if (n >= 0x0ffffff8u) {
        *next = 0;
        return FAT32_OK;
    }
    if (!fat32_cluster_ok(v, n) || n == c)
        return FAT32_INVALID;
    *next = n;
    return FAT32_OK;
}
static inline uint32_t fat32_cluster_sector(const struct fat32_volume *v, uint32_t c) {
    return v->data + (c - 2u) * v->spc;
}
static inline int fat32_decode(const uint8_t *d, struct fat32_entry *e) {
    if (d[0] == 0xe5 || (d[11] & 0x0fu) == 0x0fu || (d[11] & 8u))
        return 0;
    unsigned n = 0, end = 8, ext = 3;
    while (end && d[end - 1] == ' ')
        --end;
    while (ext && d[8 + ext - 1] == ' ')
        --ext;
    if (!end)
        return 0;
    for (unsigned i = 0; i < end; ++i) {
        uint8_t ch = d[i];
        e->name[n++] = (ch >= 33 && ch <= 126) ? (char)ch : '?';
    }
    if (ext) {
        e->name[n++] = '.';
        for (unsigned i = 0; i < ext; ++i) {
            uint8_t ch = d[8 + i];
            e->name[n++] = (ch >= 33 && ch <= 126) ? (char)ch : '?';
        }
    }
    e->name[n] = 0;
    e->attr = d[11];
    e->size = fat32_le32(d + 28);
    e->cluster = ((fat32_le16(d + 20) << 16) | fat32_le16(d + 26)) & 0x0fffffffu;
    return 1;
}
/* 回调非零表示主动结束；budget 为最多读取的目录数据扇区数。 */
static inline int fat32_root(struct fat32_volume *v, unsigned budget, fat32_visit_fn visit,
                             void *ctx) {
    if (!v || !v->total || !visit)
        return FAT32_INVALID;
    uint32_t c = v->root, steps = 0;
    while (c) {
        if (!fat32_cluster_ok(v, c) || steps++ >= v->clusters)
            return FAT32_INVALID;
        for (unsigned s = 0; s < v->spc; ++s) {
            if (!budget)
                return FAT32_LIMIT;
            --budget;
            int rc = fat32_sector(v, fat32_cluster_sector(v, c) + s);
            if (rc)
                return rc;
            for (unsigned off = 0; off < 512; off += 32) {
                const uint8_t *d = v->sector + off;
                if (!d[0])
                    return FAT32_OK;
                struct fat32_entry e;
                if (fat32_decode(d, &e) && visit(ctx, &e))
                    return FAT32_OK;
            }
        }
        int rc = fat32_next(v, c, &c);
        if (rc)
            return rc;
    }
    return FAT32_OK;
}
static inline int fat32_read_file(struct fat32_volume *v, const struct fat32_entry *e,
                                  uint32_t max_bytes, fat32_emit_fn emit, void *ctx) {
    if (!v || !v->total || !e || !emit || (e->attr & 0x18u))
        return FAT32_INVALID;
    if (e->size > max_bytes)
        return FAT32_LIMIT;
    uint32_t remaining = e->size, c = e->cluster, steps = 0;
    while (remaining) {
        if (!fat32_cluster_ok(v, c) || steps++ >= v->clusters)
            return FAT32_INVALID;
        for (unsigned s = 0; s < v->spc && remaining; ++s) {
            int rc = fat32_sector(v, fat32_cluster_sector(v, c) + s);
            if (rc)
                return rc;
            unsigned n = remaining < 512u ? remaining : 512u;
            if (emit(ctx, v->sector, n))
                return FAT32_IO;
            remaining -= n;
        }
        /* 最后一个使用的簇必须为链尾；异常循环或过长链拒绝。 */
        int rc = fat32_next(v, c, &c);
        if (rc)
            return rc;
        if ((!remaining && c) || (remaining && !c))
            return FAT32_INVALID;
    }
    return FAT32_OK;
}
#endif
