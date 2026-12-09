#include "grid.h"
#include <string.h>

Reading describe(const Cell *c)
{
    if (c->count < 3) return (Reading){0};
    unsigned a=c->mm[0], b=c->mm[1], d=c->mm[2];
    unsigned lo=a<b?a:b, hi=a>b?a:b;
    if (d<lo) lo=d;
    if (d>hi) hi=d;
    return (Reading){a+b+d-lo-hi,hi-lo,hi-lo<=40};
}

bool accept(Grid *g, uint8_t requested, const Selection *end, Result result, uint16_t mm)
{
    if (result!=OK || !end->ready || requested!=end->cell || requested>=9 ||
        mm<30 || mm>3900) return false;
    Cell *c=&g->cells[requested];
    c->id=++g->seq;
    c->mm[c->next]=mm;
    c->next=(c->next+1)%3;
    if (c->count<3) ++c->count;
    return true;
}

// Two independent pages. A slot is eligible only after its final doubleword.
static uint32_t checksum(const Grid *g)
{
    const uint8_t *p=(const uint8_t *)g;
    uint32_t c=~0u;
    for (unsigned i=0;i<sizeof *g;i++) {
        c^=p[i];
        for (int k=0;k<8;k++) c=(c>>1)^((c&1)?0xedb88320u:0);
    }
    return ~c;
}

int restore(const Store *s, Grid *out)
{
    int best=-1;
    uint32_t seq=0;
    // Within each page later slots were committed later. Check the newest first.
    for (int i=31;i>=0;i--) {
        Record r;
        memcpy(&r,s->base+128*i,sizeof r);
        if (r.seal==SEAL && r.version==1 && (best<0 || (int32_t)(r.grid.seq-seq)>0)
            && r.crc==checksum(&r.grid)) {
            best=i;
            seq=r.grid.seq;
            if (out) *out=r.grid;
        }
    }
    return best;
}

static bool blank(const uint8_t *p, unsigned n)
{
    while(n--) if (*p++!=255) return false;
    return true;
}

void encode(Record *r,const Grid *g)
{
    *r=(Record){*g,checksum(g),1,SEAL};
}
int destination(const Store *s,bool *recycle)
{
    *recycle=false;
    int last=restore(s,0);
    unsigned page=last<0?0:(unsigned)last/16;
    unsigned offset=(last+1)*128;
    while (offset<(page+1)*2048 && !blank(s->base+offset,128)) offset+=128;
    if (offset==(page+1)*2048) {
        page^=1;
        offset=page*2048;
        *recycle=!blank(s->base+offset,2048);
    }
    return offset;
}
bool save(const Store *s, const Grid *in)
{
    bool recycle;
    unsigned offset=destination(s,&recycle);
    if (recycle) {
        unsigned page=offset/2048;
        if (
            (!s->erase(page) || !blank(s->base+offset,2048))) return false;
    }
    Record r;
    encode(&r,in);
    for (unsigned i=0;i<sizeof r;i+=8) {
        uint64_t word;
        memcpy(&word,(const uint8_t *)&r+i,8);
        if (!s->write(offset+i,word) || memcmp(s->base+offset+i,&word,8)) return false;
    }
    return restore(s,0)==(int)(offset/128);
}
