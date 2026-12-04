#include "selection.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int calls, fail_at;
static uint8_t product;
static Result fake(bool write, uint8_t reg, uint8_t *buf, uint8_t n)
{
    // Bytes from the first 0x3b read in echo-inputs.vcd, including temperature.
    static const uint8_t vector[] = {0,0,0,0,0x40,0,0xef,0x5c,0,0,0,0,0,0};
    if (++calls == fail_at) return calls == 1 ? NACK : TIMEOUT;
    if (write) {
        const uint8_t regs[] = {0x6b,0x1b,0x1c};
        assert(calls>=2 && calls<=4 && n==1 && *buf==0 && reg==regs[calls-2]);
    } else if (reg==0x75) {
        assert(calls==1 && n==1);
        *buf=product;
    } else {
        assert(reg==0x3b && n==sizeof vector);
        memcpy(buf,vector,n);
    }
    return OK;
}

void test_storage(void);
int main(void)
{
    uint8_t id;
    test_storage();
    uint16_t mm = 0;
    assert(wake(fake,&id)==WRONG_ID && calls==1);
    product=0x68;
    for (fail_at=1;fail_at<=4;fail_at++) {
        calls=0;
        assert(wake(fake,&id)==(fail_at==1 ? NACK : TIMEOUT) && calls==fail_at);
    }
    calls=0;
    assert(wake(fake,&id)==OK && calls==4 && id==0x68);
    Motion m={0};
    assert(sample(fake,&m)==TIMEOUT && m.a[2]==0);
    assert(sample(fake,&m)==OK && m.a[2]==16384 && still(&m));
    assert(m.a[0]==0 && m.a[1]==0 && !m.g[0] && !m.g[1] && !m.g[2]);
    for (int i=0;i<3;i++) {
        m.g[i]=655; assert(still(&m));
        m.g[i]=656; assert(!still(&m));
        m.g[i]=-656; assert(!still(&m)); m.g[i]=0;
    }
    m.a[2]=14745; assert(!still(&m));
    m.a[2]=14746; assert(still(&m));
    m.a[2]=-18023; assert(!still(&m));
    m.a[2]=-18022; assert(still(&m));
    assert(distance(30001,&mm)==TIMEOUT && distance(0,&mm)==OUTSIDE);
    assert(distance(118,&mm)==OUTSIDE);
    assert(distance(157,&mm)==OK && mm==30);
    assert(distance(188,&mm)==OK && mm==30);
    assert(distance(176,&mm)==OK && mm==30);
    assert(distance(22941,&mm)==OK && mm==3900);
    assert(distance(22953,&mm)==OK && mm==3900);
    assert(distance(23000,&mm)==OUTSIDE && mm==3900);
    assert(distance(4353,&mm)==OK && mm==740);
    assert(band(1364)==2 && band(1365)==1 && band(2730)==1 && band(2731)==0);
    Selection s={0};
    for (int i=0;i<5;i++) {
        select_cell(&s,OK,2048,2048,OK,&m);
        assert(s.ready==(i==4));
    }
    uint16_t levels[]={4095,2048,0};
    for (int y=0;y<3;y++) for (int x=0;x<3;x++) {
        select_cell(&s,OK,levels[x],levels[y],OK,&m);
        assert(!s.ready);
        select_cell(&s,OK,levels[x],levels[y],OK,&m);
        assert(s.ready && s.cell==y*3+x);
    }
    select_cell(&s,OK,0,0,NACK,&m); assert(!s.ready);
    select_cell(&s,OK,4096,0,OK,&m); assert(!s.repeats);
    select_cell(&s,OK,0,4096,OK,&m); assert(!s.repeats);
    select_cell(&s,TIMEOUT,0,0,OK,&m); assert(!s.repeats);
    puts("PASS: 9 positions, 5-sample gate, 14 captured bytes, NACK/ID/timeout, pulse and motion boundaries");
}
