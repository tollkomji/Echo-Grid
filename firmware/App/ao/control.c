#include "app.h"
#include <string.h>
typedef struct {
    QActive super;
    QTimeEvt beat,expiry;
    Grid grid;
    Selection sel;
    unsigned errors,refused,link,number,at,last,origin,requested,pulse,sent;
    uint16_t mm;
    Result result;
    bool interrupted,reloading,pending_report;
} Control;
static Control station;
QActive *const control=&station.super;
static QState online(Control *me,QEvt const *e);
static QState idle(Control *me,QEvt const *e);
static QState gating(Control *me,QEvt const *e);
static QState ranging(Control *me,QEvt const *e);
static QState verifying(Control *me,QEvt const *e);
static QState saving(Control *me,QEvt const *e);
static QState initial(Control *me,void const *par){
    me->grid=*(Grid const *)par;
    QTimeEvt_armX(&me->beat,MS(5000),MS(5000));
    return Q_TRAN(&idle);
}
void init_control(void){
    QActive_ctor(control,Q_STATE_CAST(&initial));
    QTimeEvt_ctorX(&station.beat,control,BEAT,0);
    QTimeEvt_ctorX(&station.expiry,control,EXPIRE,0);

}
static void print(unsigned what,unsigned at,unsigned a,unsigned b,unsigned c,unsigned d,unsigned f){
    Msg *p=Q_NEW_X(Msg,2,PRINT);
    if(!p){dropped++;return;}
    p->at=at;p->g=what;p->a=a;p->b=b;p->c=c;p->d=d;p->f=f;
    if(!QACTIVE_POST_X(uart,&p->super,2,0))dropped++;
}
static void status(Control *me,unsigned kind){
    print(kind,micros(),me->sel.cell,me->sel.ready,me->link,me->errors,me->refused);
}
static void update(Control *me,Msg const *p){
    me->sel.cell=p->a;me->sel.ready=p->b;me->link=p->c;me->errors=p->d;
    if(!p->b || p->a!=me->requested)me->interrupted=true;
    if(p->g)status(me,STATE);
}
static void request(Control *me){
    me->sent=micros();QACTIVE_POST(inputs,&check,0);
}
static QState online(Control *me,QEvt const *e){
    static QEvt const off=QEVT_INITIALIZER(BUS_OFF),on=QEVT_INITIALIZER(BUS_ON);
    switch(e->sig){
    case SAMPLE:update(me,Q_EVT_CAST(Msg));return Q_HANDLED();
    case BEAT:
        print(HEART,micros(),++me->number,me->grid.seq,lost,missed,stack_peak());
        return Q_HANDLED();
    case LOADED:{
        me->reloading=false;
        Image const *copy=Q_EVT_CAST(Image);
        print(RELOAD,micros(),copy->at,copy->copy.seq,!memcmp(&me->grid,&copy->copy,sizeof(Grid)),0,0);
        if(me->pending_report){me->pending_report=false;status(me,REPORT);}
        return Q_HANDLED();}
    case LINE:{
        Incoming const *p=Q_EVT_CAST(Incoming);
        measure_delay(&irq_worst,p->at);
        if(!strcmp(p->text,"MAP")){
            Image *r=Q_NEW_X(Image,2,MAP_REQ);
            if(r){
                r->at=p->at;r->copy=me->grid;
                QACTIVE_POST(uart,&r->super,0);
            }else print(FULL,p->at,0,0,0,0,0);
        }else if(!strcmp(p->text,"SCAN")){
            me->refused++;print(SCAN,p->at,0,me->sel.cell,0,0,0);
        }else if(!strcmp(p->text,"STATUS"))status(me,STATE);
        else if(!strcmp(p->text,"STATS") || !strcmp(p->text,"TASKS") ||
                !strcmp(p->text,"STACK") || !strcmp(p->text,"QSTAT")){
            if(me->reloading)me->pending_report=true;else status(me,REPORT);
        }
        else if(!strcmp(p->text,"OFF")||!strcmp(p->text,"ON")){
            bool bad=p->text[1]=='F';
            QACTIVE_POST(inputs,bad?&off:&on,0);
            print(FAULT,p->at,bad,0,0,0,0);
        }else print(INVALID_CMD,p->at,0,0,0,0,0);
        add(CMD,micros()-p->at);
        return Q_HANDLED();}
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState idle(Control *me,QEvt const *e){
    static QEvt const load=QEVT_INITIALIZER(LOAD);
    if(e->sig==LINE){
        Incoming const *p=Q_EVT_CAST(Incoming);
        if(!strcmp(p->text,"SCAN")){
            measure_delay(&irq_worst,p->at);
            me->at=p->at;request(me);
            return Q_TRAN(&gating);
        }
        if(!strcmp(p->text,"RELOAD") && !me->reloading){
            me->reloading=true;
            QACTIVE_POST(store,&load,0);return Q_HANDLED();
        }
    }
    return Q_SUPER(&online);
}
// A marked reply may be lost. A later sampling cycle then closes the
// outstanding transaction instead of keeping Control busy indefinitely.
static bool answers(Control const *me,Msg const *p){
    return p->f || (int32_t)(p->at-me->sent)>=20000;
}
static QState gating(Control *me,QEvt const *e){
    if(e->sig==SAMPLE && answers(me,Q_EVT_CAST(Msg))){
        update(me,Q_EVT_CAST(Msg));measure_delay(&bus_max,me->sent);
        bool go=me->sel.ready && (!me->last || micros()-me->last>=65050);
        print(SCAN,me->at,go,me->sel.cell,0,0,0);
        if(!go){me->refused++;return Q_TRAN(&idle);}
        me->requested=me->sel.cell;me->interrupted=false;
        return Q_TRAN(&ranging);
    }
    return Q_SUPER(&online);
}
static QState ranging(Control *me,QEvt const *e){
    switch(e->sig){
    case Q_ENTRY_SIG:
        me->last=micros();me->origin=timer();me->pulse=me->mm=0;
        trigger_level(true);
        QTimeEvt_armX(&me->expiry,MS(30)+1,0);
        // Avoid a second dispatch if the timer setup already met TRIG minimum.
        if((uint16_t)(timer()-me->origin)>=20)trigger_level(false);
        else QACTIVE_POST(control,&drop_trig,0);
        return Q_HANDLED();
    case DROP_TRIG:trigger_level(false);return Q_HANDLED();
    case Q_EXIT_SIG:QTimeEvt_disarm(&me->expiry);return Q_HANDLED();
    case EDGE:case EXPIRE:
        me->result=TIMEOUT;
        if(e->sig==EDGE && (uint16_t)(Q_EVT_CAST(Incoming)->at-me->origin)<=30000){
            me->pulse=Q_EVT_CAST(Incoming)->width;
            me->result=distance(me->pulse,&me->mm);
        }
        add(RANGE,micros()-me->last);
        request(me);return Q_TRAN(&verifying);
    default:return Q_SUPER(&online);
    }
}
static void result(Control *me,bool saved){
    print(READING,micros(),me->grid.seq,me->pulse,me->mm,me->result,
        (me->result==OK && !me->interrupted)+2*saved);
    add(CMD,micros()-me->at);
}
static QState verifying(Control *me,QEvt const *e){
    if(e->sig==SAMPLE && answers(me,Q_EVT_CAST(Msg))){
        update(me,Q_EVT_CAST(Msg));measure_delay(&bus_max,me->sent);
        // A gap across ECHO cannot prove uninterrupted orientation.
        if(!Q_EVT_CAST(Msg)->f)me->interrupted=true;
        if(!me->interrupted && accept(&me->grid,me->requested,&me->sel,me->result,me->mm)){
            Image *r=Q_NEW(Image,SAVE_REQ);r->copy=me->grid;
            QACTIVE_POST(store,&r->super,0);
            return Q_TRAN(&saving);
        }
        me->refused++;result(me,false);return Q_TRAN(&idle);
    }
    return Q_SUPER(&online);
}
static QState saving(Control *me,QEvt const *e){
    if(e->sig==SAVED){
        measure_delay(&switch_worst,Q_EVT_CAST(Msg)->at);
        me->interrupted=false;
        result(me,Q_EVT_CAST(Msg)->a);return Q_TRAN(&idle);
    }
    return Q_SUPER(&online);
}
