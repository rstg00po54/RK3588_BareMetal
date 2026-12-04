/* 无需板卡：稀疏 FAT32 模拟块设备，验证 BPB、根目录、跨簇读取和边界。 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../../include/fat32_ro.h"

#define START 131072u
#define TOTAL 70000u
#define DATA 632u
struct fixture {
    unsigned reads, invalid_read, bad_bpb, bad_chain, root_loop;
    struct fat32_entry entry;
    unsigned found, bytes;
};
static void le16(uint8_t *p, uint32_t n) {
    p[0] = n;
    p[1] = n >> 8;
}
static void le32(uint8_t *p, uint32_t n) {
    le16(p, n);
    le16(p + 2, n >> 16);
}
static int read_sector(void *ctx, uint32_t lba, uint8_t *b) {
    struct fixture *f = ctx;
    ++f->reads;
    if (lba < START || lba - START >= TOTAL) {
        ++f->invalid_read;
        return -1;
    }
    memset(b, 0, 512);
    switch (lba - START) {
        case 0:
            le16(b + 11, f->bad_bpb ? 4096 : 512);
            b[13] = 1;
            le16(b + 14, 32);
            b[16] = 1;
            le32(b + 32, TOTAL);
            le32(b + 36, 600);
            le32(b + 44, 2);
            b[510] = 0x55;
            b[511] = 0xaa;
            break;
        case 32:
            le32(b + 8, f->root_loop ? 5 : 0x0fffffff);
            le32(b + 12, 4);
            le32(b + 16, f->bad_chain ? 3 : 0x0fffffff);
            le32(b + 20, 2);
            break;
        case DATA:
            if (f->root_loop) {
                memset(b, 0xe5, 512);
                break;
            }
            memset(b, 0xe5, 32);
            b[32] = 0x41;
            b[43] = 0x0f;
            memcpy(b + 64, "HELLO   TXT", 11);
            b[75] = 0x20;
            le16(b + 64 + 26, 3);
            le32(b + 64 + 28, 700);
            break;
        case DATA + 1:
            memset(b, 'A', 512);
            break;
        case DATA + 2:
            memset(b, 'B', 512);
            break;
        case DATA + 3:
            memset(b, 0xe5, 512);
            break;
        default:
            return -1;
    }
    return 0;
}
static int visit(void *ctx, const struct fat32_entry *e) {
    struct fixture *f = ctx;
    assert(!strcmp(e->name, "HELLO.TXT"));
    assert(e->size == 700 && e->cluster == 3 && e->attr == 0x20);
    f->entry = *e;
    ++f->found;
    return 0;
}
static int emit(void *ctx, const uint8_t *b, unsigned n) {
    struct fixture *f = ctx;
    for (unsigned i = 0; i < n; ++i)
        assert(b[i] == (f->bytes + i < 512 ? 'A' : 'B'));
    f->bytes += n;
    return 0;
}
int main(void) {
    struct fixture f = {0};
    struct fat32_volume v = {0};
    assert(fat32_mount(&v, read_sector, &f, START, TOTAL) == FAT32_OK);
    assert(v.data == DATA && v.clusters == TOTAL - DATA);
    assert(fat32_root(&v, 8, visit, &f) == FAT32_OK && f.found == 1);
    assert(fat32_read_file(&v, &f.entry, 699, emit, &f) == FAT32_LIMIT);
    assert(f.bytes == 0);
    assert(fat32_read_file(&v, &f.entry, 700, emit, &f) == FAT32_OK && f.bytes == 700);
    f.bytes = 0;
    f.bad_chain = 1;
    assert(fat32_read_file(&v, &f.entry, 700, emit, &f) == FAT32_INVALID);
    f.bad_chain = 0;
    f.root_loop = 1;
    assert(fat32_root(&v, 4, visit, &f) == FAT32_LIMIT);
    f.root_loop = 0;
    f.bad_bpb = 1;
    assert(fat32_mount(&v, read_sector, &f, START, TOTAL) == FAT32_INVALID);
    f.bad_bpb = 0;
    assert(fat32_mount(&v, read_sector, &f, START, TOTAL - 1) == FAT32_INVALID);
    assert(fat32_mount(&v, read_sector, &f, 0xffffffffu, TOTAL) == FAT32_INVALID);
    assert(!f.invalid_read);
    puts("FAT32 RO MODEL PASS");
    return 0;
}
