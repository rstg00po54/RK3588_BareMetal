#include "post528_walk.h"
/* Original ac20/ac44, success path. Unlike original, stop on first
 * error rather than proceed to further training with bad memory. */
int post528_walk_reference(const struct post528_walk_io *i, struct post528_walk_result *r)
{
    if (!i || !i->read32 || !i->write32 || !r)
        return -1;
    *r = (struct post528_walk_result){0};
    for (unsigned ch = 0; ch < 4; ch++)
        for (unsigned inv = 0; inv < 2; inv++)
        {
            uint64_t base = (uint64_t)ch << 33;
            r->channel = ch;
            for (unsigned read = 0; read < 2; read++)
                for (unsigned j = 0; j < 16; j++)
                {
                    r->phase = 2 * inv + read + 1;
                    r->index = j;
                    r->address = base + 4 * j;
                    uint32_t v = UINT32_C(1) << j;
                    r->expected = inv ? ~v : v;
                    if (!read)
                    {
                        if (i->write32(i->ctx, r->address, r->expected))
                            return -2;
                        r->writes++;
                    }
                    else
                    {
                        if (i->read32(i->ctx, r->address, &r->actual))
                            return -3;
                        r->reads++;
                        if (r->actual != r->expected)
                            return -4;
                    }
                }
        }
    r->channel = 4;
    r->phase = 0;
    return 0;
}
