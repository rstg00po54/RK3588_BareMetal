#include "vendor1848_main.h"
unsigned report_size(void)
{
    return sizeof(struct vendor1848_main_result);
}
void report_fields(const struct vendor1848_main_result *r, unsigned *a)
{
    a[0] = r->stage;
    a[1] = (unsigned)r->error;
    a[2] = r->ch;
    a[3] = r->trained;
    a[4] = r->prefix.stage;
    a[5] = r->tempmap.stage;
    a[6] = r->tempmap.helper;
    a[7] = r->walk.stage;
    a[8] = r->map.stage;
    for (unsigned i = 0; i < 4; i++)
    {
        a[9 + i] = r->late[i].stage;
        a[13 + i] = r->late[i].entry.stage;
        a[17 + i] = r->late[i].phy.valid;
        a[21 + i] = r->late[i].dram.best.valid;
    }
}
