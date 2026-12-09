#include "app.h"
#include <string.h>
typedef struct {
    QActive super;
    union { Record image; uint32_t words[32]; } block;
    unsigned off,index,begin;
    bool erase;
} Writer;
static Writer writer;
QActive *const store=&writer.super;
static const Store area={.base=(uint8_t const *)0x08007000u};
static QState free_slot(Writer *me,QEvt const *e);
static QState programming(Writer *me,QEvt const *e);
static QState initial(Writer *me,void const *p){
    (void)p;return Q_TRAN(&free_slot);
}
void init_store(void){QActive_ctor(store,Q_STATE_CAST(&initial));}
static void issue(Writer *me){
    if(!start_write(me->off+me->index,me->erase?NULL:me->block.words+me->index/4))
        me->index=128;
    QACTIVE_POST(store,&step,0);
}
static QState free_slot(Writer *me,QEvt const *e){
    if(e->sig==LOAD){
        Image *r=Q_NEW(Image,LOADED);
        r->copy=(Grid){0};
        r->at=load_grid(&r->copy)+1;
        QACTIVE_POST(control,&r->super,0);
        return Q_HANDLED();
    }
    if(e->sig==SAVE_REQ){
        me->begin=micros();
        me->off=destination(&area,&me->erase);
        encode(&me->block.image,&Q_EVT_CAST(Image)->copy);
        me->index=0;issue(me);
        return Q_TRAN(&programming);
    }
    return Q_SUPER(&QHsm_top);
}
static QState programming(Writer *me,QEvt const *e){
    if(e->sig!=STEP)return Q_SUPER(&QHsm_top);
    int ok=me->index==128?0:write_result();
    if(ok<0 && micros()-me->begin<60000){
        QACTIVE_POST(store,&step,0);return Q_HANDLED();
    }
    if(me->erase){
        erase_rc=ok==1?0:1;
        memcpy(&word,area.base+me->off,4);
        me->erase=false;
        for(unsigned i=0;i<2048;i++)if(area.base[me->off+i]!=255){ok=0;break;}
    }else if(ok==1){
        if(memcmp(area.base+me->off+me->index,me->block.words+me->index/4,8))ok=0;
        me->index+=8;
    }
    if(ok==1 && me->index<128){issue(me);return Q_HANDLED();}
    bool valid=ok==1 && load_grid(NULL)==(int)(me->off/128);
    if(valid)stored++;else lost++;
    add(SAVE,micros()-me->begin);
    Msg *done=Q_NEW(Msg,SAVED);done->a=valid;done->at=micros();
    QACTIVE_POST(control,&done->super,0);
    return Q_TRAN(&free_slot);
}
