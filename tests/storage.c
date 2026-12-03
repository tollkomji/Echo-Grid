#include "grid.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint8_t flash[4096];
static int budget, fail_erase, bad;
static bool erase(unsigned page)
{
    assert(page<2);
    if (fail_erase) return false;
    memset(flash+page*2048,255,2048);
    return true;
}
static bool write64(unsigned off,uint64_t word)
{
    assert(off<=4088 && off%8==0);
    if (!budget--) return false;
    for (unsigned i=0;i<8;i++) assert(flash[off+i]==255);
    memcpy(flash+off,&word,8);
    if (bad) flash[off]^=1;
    return true;
}
void test_storage(void)
{
    Store s={flash,erase,write64};
    Grid g={0}, got={0};
    Selection end={.ready=true,.cell=1};
    assert(!accept(&g,0,&end,OK,740));
    assert(!accept(&g,1,&end,TIMEOUT,740));
    end.ready=false; assert(!accept(&g,1,&end,OK,740));
    end.ready=true;
    unsigned a[]={740,760,750,900};
    for (int i=0;i<4;i++) {
        end.cell=1; assert(accept(&g,1,&end,OK,a[i]));
        end.cell=5; assert(accept(&g,5,&end,OK,3900));
        Reading r=describe(&g.cells[1]);
        assert(r.valid==(i==2));
        if (i==2) assert(r.median==750 && r.spread==20);
        if (i==3) assert(r.median==760 && r.spread==150);
    }
    assert(describe(&g.cells[5]).median==3900);
    memset(flash,255,sizeof flash);
    assert(restore(&s,&got)<0);
    budget=10000;
    for (unsigned i=0;i<32;i++) {++g.seq;assert(save(&s,&g));}
    Grid prev=g; ++g.seq;
    fail_erase=1; assert(!save(&s,&g)); fail_erase=0;
    unsigned char original[4096]; memcpy(original,flash,4096);
    for (int i=0;i<16;i++) {
        memcpy(flash,original,4096);
        budget=i; assert(!save(&s,&g));
        assert(restore(&s,&got)==31 && !memcmp(&prev,&got,sizeof got));
    }
    budget=10000;bad=1;assert(!save(&s,&g));bad=0;
    assert(save(&s,&g));
    int idx=restore(&s,&got); assert(idx>=0 && !memcmp(&g,&got,sizeof g));
    flash[idx*128+112]^=1;
    assert(restore(&s,&got)==31 && !memcmp(&prev,&got,sizeof got));
    assert((uint32_t)(5u-(UINT32_MAX-7))==13);
    puts("PASS: 2 cells, median 750/20 -> 760/150, 32 records, erase failure, 16 power cuts, bad readback, restart, CRC, wrap");
}
