#include "internal.h"

#if defined(RK3588_EMMC_WRITE_TEST) && RK3588_EMMC_WRITE_TEST
/* 私有测试协议 d9=512B 分段上传，da=显式 CRC32 写入，db=窗口/CID。
 * 不支持 rkdeveloptool wl，也不允许改动窗口以外的 LBA。 */
int write_test_command(const volatile unsigned char *p, unsigned op) {
    const struct rk3588_mmc_card *card = emmc_probe_card();
    if (!storage_ready || !card || !hot_cpu_ok() || !read_guards() || p[14] != 16 ||
        EMMC_WRITE_TEST_LBA >= card->sectors || 4u > card->sectors - EMMC_WRITE_TEST_LBA)
        return 0;
    if (op == 0xdb && p[12] == 0x80 && S.residue == 28) {
        volatile unsigned char *out = rock_in();
        put_le(out, 0x31545745u);
        put_le(out + 4, EMMC_WRITE_TEST_LBA);
        put_le(out + 8, 4);
        for (unsigned i = 0; i < 4; ++i)
            put_le(out + 12 + 4 * i, card->cid[i]);
        return rock_data(28);
    }
    if (op == 0xd9 && p[12] == 0 && S.residue == 512) {
        unsigned n = get_le(p + 16);
        if (!n)
            write_staged = 0;
        if (n >= 4 || n != write_staged)
            return 0;
        write_offset = n;
        S.bulk_phase = 6;
        return bulk_xfer(2, 512);
    }
    if (op == 0xda && p[12] == 0 && !S.residue) {
        uint32_t lba = get_le(p + 16), count = get_le(p + 20);
        uint32_t expected = get_le(p + 24);
        unsigned staged = write_staged;
        write_staged = 0; /* 一次性提交 */
        if (lba != EMMC_WRITE_TEST_LBA || (count != 1 && count != 4) || count != staged)
            return rock_csw();
        const volatile uint8_t *src = (const volatile uint8_t *)READ_BUF_ADDR;
        if (loader_crc32(src, count * 512u) != expected)
            return rock_csw();
        barrier();
        if (emmc_probe_write_test(lba, count)) {
            storage_ready = 0;
            return rock_csw(); /* 失败状态，不自动重写 */
        }
        S.csw_status = 0;
        return rock_csw();
    }
    return 0;
}
#endif
