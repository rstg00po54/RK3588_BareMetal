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

#define SECTOR 512u
#define MAX_RW 128u
#define MAX_ERASE 32768u
struct link {
    libusb_device_handle *dev;
    uint32_t tag;
    uint32_t capacity;
    unsigned group;
};

static uint32_t le32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static void put32(unsigned char *p, uint32_t v) {
    for (unsigned n = 0; n < 4; ++n) p[n] = (unsigned char)(v >> (8*n));
}
static int own_loader(const struct libusb_device_descriptor *d) {
    return d->idVendor == 0x2207 && d->idProduct == 0x350b &&
           (d->bcdUSB & 1) && d->bcdDevice >= 0x0900;
}
static int open_loader(libusb_context *ctx, struct link *l) {
    libusb_device **list = NULL, *found = NULL;
    ssize_t n = libusb_get_device_list(ctx, &list);
    unsigned matches = 0;
    if (n < 0) return -1;
    for (ssize_t i = 0; i < n; ++i) {
        struct libusb_device_descriptor d;
        if (!libusb_get_device_descriptor(list[i], &d) && own_loader(&d)) {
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
                    if ((e->bmAttributes & 3u) != LIBUSB_TRANSFER_TYPE_BULK) continue;
                    if (e->bEndpointAddress == 1) eps |= 1;
                    if (e->bEndpointAddress == 0x81) eps |= 2;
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
        fprintf(stderr, "需要唯一的自研 V9+ Loader，找到 %u 台；检查 USB 和权限。\n", matches);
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
static int list_devices(libusb_context *ctx) {
    libusb_device **list = NULL;
    ssize_t n = libusb_get_device_list(ctx, &list);
    if (n < 0) return -1;
    for (ssize_t i = 0; i < n; ++i) {
        struct libusb_device_descriptor d;
        if (libusb_get_device_descriptor(list[i], &d)) continue;
        if ((d.idVendor == 0x2207 && d.idProduct == 0x350b) ||
            (d.idVendor == 0x1209 && d.idProduct == 0x0447))
            printf("%03u:%03u %04x:%04x %s\n", libusb_get_bus_number(list[i]),
                   libusb_get_device_address(list[i]), d.idVendor, d.idProduct,
                   own_loader(&d) ? "自研 Loader" : "MaskROM/EP0/其他 RockUSB");
    }
    libusb_free_device_list(list, 1);
    return 0;
}
static int bulk(struct link *l, unsigned char ep, unsigned char *p,
                unsigned len, unsigned timeout) {
    int done = 0;
    int rc = libusb_bulk_transfer(l->dev, ep, p, (int)len, &done, timeout);
    if (rc || done != (int)len) {
        fprintf(stderr, "USB 传输失败：ep=%02x %d/%u (%s)\n",
                ep, done, len, libusb_error_name(rc));
        return -1;
    }
    return 0;
}
static void cbw_make(unsigned char p[31], uint32_t tag, unsigned op,
                     unsigned in, unsigned len, uint32_t lba, unsigned count,
                     unsigned cdb_len) {
    memset(p, 0, 31);
    put32(p, 0x43425355u);
    put32(p+4, tag);
    put32(p+8, len);
    p[12] = in ? 0x80 : 0;
    p[14] = (unsigned char)cdb_len;
    p[15] = (unsigned char)op;
    if (cdb_len == 10) {
        for (unsigned n = 0; n < 4; ++n) p[17+n] = (unsigned char)(lba >> (24-8*n));
        p[22] = (unsigned char)(count >> 8);
        p[23] = (unsigned char)count;
    }
}
static int command(struct link *l, unsigned op, unsigned in, unsigned char *data,
                   unsigned len, uint32_t lba, unsigned count, unsigned cdb_len) {
    unsigned char p[31], csw[13];
    uint32_t tag = ++l->tag;
    cbw_make(p, tag, op, in, len, lba, count, cdb_len);
    if (bulk(l, 1, p, sizeof p, 5000) ||
        (len && bulk(l, in ? 0x81 : 1, data, len, 10000)) ||
        bulk(l, 0x81, csw, sizeof csw, op == 0x25 ? 180000 : 10000))
        return -1;
    if (le32(csw) != 0x53425355u || le32(csw+4) != tag ||
        le32(csw+8) || csw[12]) {
        fprintf(stderr, "命令 %02x 失败，CSW status=%u residue=%" PRIu32 "\n",
                op, csw[12], le32(csw+8));
        return -1;
    }
    return 0;
}
static int identify(struct link *l) {
    unsigned char id[5], info[11];
    if (command(l, 0x01, 1, id, sizeof id, 0, 0, 6) ||
        memcmp(id, "EMMC", 4) ||
        command(l, 0x1a, 1, info, sizeof info, 0, 0, 6)) {
        fprintf(stderr, "无法确认 eMMC 类型和容量。\n");
        return -1;
    }
    l->capacity = le32(info);
    l->group = (unsigned)info[4] | (unsigned)info[5] << 8;
    return l->capacity ? 0 : -1;
}
static int bounds(uint32_t capacity, uint32_t lba, uint32_t count) {
    return count && lba < capacity && count <= capacity-lba;
}
static int number(const char *s, uint32_t *out) {
    char *end;
    if (!s[0] || s[0] < '0' || s[0] > '9') return -1;
    errno = 0;
    unsigned long long v = strtoull(s, &end, 0);
    if (errno || *end || v > UINT32_MAX) return -1;
    *out = (uint32_t)v;
    return 0;
}
static void progress(uint32_t done, uint32_t total) {
    if (done == total || !(done % 2048u)) {
        fprintf(stderr, "\r%" PRIu32 "/%" PRIu32 " 扇区 (%.1f%%)", done, total,
                100.0 * done / total);
        if (done == total) fputc('\n', stderr);
    }
}
static int read_range(struct link *l, uint32_t lba, uint32_t count,
                      const char *file, int zero) {
    unsigned char buf[MAX_RW*SECTOR];
    if (!bounds(l->capacity, lba, count)) return -1;
    FILE *f = zero ? NULL : fopen(file, "wbx");
    if (!zero && !f) { perror(file); return -1; }
    int rc = 0;
    for (uint32_t done = 0; done < count;) {
        unsigned n = count-done > MAX_RW ? MAX_RW : count-done;
        if (command(l, 0x14, 1, buf, n*SECTOR, lba+done, n, 10)) { rc=-1; break; }
        if (zero) {
            for (unsigned j=0; j<n*SECTOR; ++j) {
                if (buf[j]) {
                    fprintf(stderr, "\n非零数据：LBA %" PRIu32 " 字节 %u\n",
                            lba+done+j/SECTOR, j%SECTOR);
                    rc=-1;
                    break;
                }
            }
            if (rc) break;
        } else if (fwrite(buf, SECTOR, n, f) != n) { rc=-1; break; }
        done += n;
        progress(done, count);
    }
    if (f && fclose(f)) rc=-1;
    if (!rc && zero) puts("ZERO PASS");
    return rc;
}
static int write_range(struct link *l, uint32_t lba, const char *file) {
    unsigned char buf[MAX_RW*SECTOR], verify[MAX_RW*SECTOR];
    FILE *f = fopen(file, "rb");
    if (!f) { perror(file); return -1; }
    int rc=-1;
    if (fseeko(f, 0, SEEK_END)) goto end;
    off_t bytes=ftello(f);
    if (bytes <= 0 || bytes % SECTOR || (uint64_t)bytes/SECTOR > UINT32_MAX ||
        fseeko(f, 0, SEEK_SET)) goto end;
    uint32_t count=(uint32_t)((uint64_t)bytes/SECTOR);
    if (!bounds(l->capacity,lba,count)) goto end;
    for (uint32_t done=0; done<count;) {
        unsigned n=count-done>MAX_RW?MAX_RW:count-done;
        if (fread(buf,SECTOR,n,f)!=n ||
            command(l,0x15,0,buf,n*SECTOR,lba+done,n,10) ||
            command(l,0x14,1,verify,n*SECTOR,lba+done,n,10) ||
            memcmp(buf,verify,n*SECTOR)) {
            fprintf(stderr,"\n写入/读回失败：LBA %" PRIu32 "\n",lba+done);
            goto end;
        }
        done+=n;
        progress(done,count);
    }
    puts("WRITE + READBACK PASS");
    rc=0;
end:
    fclose(f);
    return rc;
}
static int erase_range(struct link *l,uint32_t lba,uint32_t count) {
    unsigned g=l->group;
    if (!g || g>MAX_ERASE || MAX_ERASE%g || !bounds(l->capacity,lba,count) ||
        lba%g || count%g) return -1;
    for (uint32_t done=0; done<count;) {
        unsigned n=count-done>MAX_ERASE?MAX_ERASE:count-done;
        if (command(l,0x25,0,NULL,0,lba+done,n,10)) {
            fprintf(stderr,"\n擦除失败：LBA %" PRIu32 "\n",lba+done);
            return -1;
        }
        done+=n;
        progress(done,count);
    }
    puts("ERASE COMMAND PASS");
    return 0;
}
static int selftest(void) {
    unsigned char p[31];
    cbw_make(p,0x12345678u,0x25,0,0,0x11223344u,32768,10);
    const unsigned char expect[31]={
        0x55,0x53,0x42,0x43,0x78,0x56,0x34,0x12,0,0,0,0,0,0,10,
        0x25,0,0x11,0x22,0x33,0x44,0,0x80,0,0,0,0,0,0,0,0
    };
    uint32_t n=0;
    if (memcmp(p,expect,sizeof p) || !bounds(61472768,61472640,128) ||
        bounds(61472768,61472640,129) || bounds(61472768,61472768,1) ||
        number("0x100",&n) || n!=256 || !number("-1",&n) ||
        !number("4294967296",&n)) return 1;
    puts("RKBOOT MODEL PASS");
    return 0;
}
static void usage(void) {
    puts("rkboot ls | info | selftest\n"
         "rkboot read LBA 扇区数 输出文件\n"
         "rkboot verify-zero LBA 扇区数\n"
         "rkboot write LBA 原始镜像 --yes\n"
         "rkboot erase LBA 扇区数 --yes\n"
         "rkboot erase-all --yes\n"
         "地址单位为512字节扇区；写擦仅允许已显式启用对应功能的自研 Loader。");
}
int main(int argc,char **argv) {
    if (argc<2 || !strcmp(argv[1],"--help")) { usage(); return argc<2?1:0; }
    if (argc==2 && !strcmp(argv[1],"selftest")) return selftest();
    const char *op=argv[1];
    uint32_t lba=0,count=0;
    int mode=0;
    if (argc==2 && !strcmp(op,"ls")) mode=1;
    else if (argc==2 && !strcmp(op,"info")) mode=2;
    else if (argc==5 && !strcmp(op,"read") && !number(argv[2],&lba) && !number(argv[3],&count)) mode=3;
    else if (argc==4 && !strcmp(op,"verify-zero") && !number(argv[2],&lba) && !number(argv[3],&count)) mode=4;
    else if (argc==5 && !strcmp(op,"write") && !number(argv[2],&lba) && !strcmp(argv[4],"--yes")) mode=5;
    else if (argc==5 && !strcmp(op,"erase") && !number(argv[2],&lba) && !number(argv[3],&count) && !strcmp(argv[4],"--yes")) mode=6;
    else if (argc==3 && !strcmp(op,"erase-all") && !strcmp(argv[2],"--yes")) mode=7;
    if (!mode) { usage(); return 1; }
    libusb_context *ctx=NULL;
    if (libusb_init(&ctx)) { fputs("libusb 初始化失败\n",stderr); return 1; }
    struct link l={0};
    int rc=-1;
    if (mode==1) rc=list_devices(ctx);
    else if (!open_loader(ctx,&l) && !identify(&l)) {
        if (mode==2) {
            printf("自研 Loader / eMMC 用户区\n容量：%" PRIu32 " 扇区 (%.2f GiB)\n擦除组：%u 扇区\n",
                   l.capacity,(double)l.capacity/2097152.0,l.group);
            rc=0;
        } else if (mode==3) rc=read_range(&l,lba,count,argv[4],0);
        else if (mode==4) rc=read_range(&l,lba,count,NULL,1);
        else if (mode==5) rc=write_range(&l,lba,argv[3]);
        else if (mode==6) rc=erase_range(&l,lba,count);
        else if (mode==7) rc=erase_range(&l,0,l.capacity);
    }
    if (l.dev) {
        libusb_release_interface(l.dev,0);
        libusb_close(l.dev);
    }
    libusb_exit(ctx);
    if (rc) fputs("\n操作失败或范围/参数不合法；不自动重试。部分数据可能已改变。\n",stderr);
    return rc?1:0;
}
