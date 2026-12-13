#include "app.h"
typedef struct {
    QActive super;
    Image maps[4];
    Msg jobs[10];
    unsigned m,n,row,begin;
    int report;
    bool csv,reply;
    Msg state;
    QTimeEvt watchdog;
} Console;
static Console output;
QActive *const uart=&output.super;
static QState ready(Console *me,QEvt const *e);
static QState sending(Console *me,QEvt const *e);
static QState initial(Console *me,void const *arg){
    (void)arg;return Q_TRAN(&ready);
}
static unsigned txerr;
void init_uart(void){
    QActive_ctor(uart,Q_STATE_CAST(&initial));
    QTimeEvt_ctorX(&output.watchdog,uart,TX_TIMEOUT,0);
}
static const char *names[]={"adc","imu","period","jitter","loop","echo","save","map","latency","cmd","tx"};
static void state(Msg const *p){
    tx_line("STATUS t=%u cell=%u ready=%u imu=%u errors=%u reject=%u rx=%u ore=%u drop=%u txerr=%u",
        now_ms(),p->a,p->b,p->c,p->d,p->f,rx,ore,dropped,txerr);
}
static void report(Console *me){
    unsigned i=me->report++;
    if(i==1){
        unsigned idle=idle_total(),now=now_ms(),dt=now-start_t;
        tx_line("TOTAL t=%u active_us=%u elapsed_ms=%u missed=%u msp=%u saved=%u lost=%u erase=%u rc=%u word=%x",
            now,dt*1000u-idle,dt,missed,stack_peak(),stored,lost,erases,erase_rc,word);
    }else if(i<NUM+2){
        Stat s=stats[i-2];
        tx_line("STAT name=%s n=%u min_us=%u avg_us=%u max_us=%u sum=%u",names[i-2],s.n,s.min,s.n?s.sum/s.n:0,s.max,s.sum);
    }else if(i==NUM+2)state(&me->state);
    else if(i==NUM+3)tx_line("RESOURCE uart_max=%u bus_max=%u",uart_max,bus_max);
    else if(!diagnostic_line(i-NUM-4)){
        me->report=0;tx_line("END t=%u",now_ms());
    }
}
static void line(Console *me,Msg const *p){
    unsigned dt=micros()-p->at;
    if(dt>uart_max && p->g!=SCAN)uart_max=dt;
    switch(p->g){
    case SCAN:
        add(REACT,dt);reply_pin(true);me->reply=true;
        tx_line("SCAN t=%u us=%u go=%u cell=%u",now_ms(),dt,p->a,p->b);break;
    case READING:
        tx_line("R id=%u pulse=%u mm=%u code=%u accepted=%u saved=%u",p->a,p->b,p->c,p->d,p->f&1,p->f>>1);break;
    case STATE:state(p);break;
    case FAULT:tx_line("FAULT t=%u off=%u",now_ms(),p->a);break;
    case RELOAD:tx_line("RELOAD slot_plus1=%u id=%u equal=%u",p->a,p->b,p->c);break;
    case HEART:tx_line("BEAT n=%u t=%u id=%u lost=%u missed=%u msp=%u",p->a,p->at/1000,p->b,p->c,p->d,p->f);break;
    case REPORT:
        me->state.a=p->a;me->state.b=p->b;me->state.c=p->c;me->state.d=p->d;me->state.f=p->f;
        me->report=1;report(me);break;
    case FULL:tx_line("ERR map_full");break;
    default:tx_line("ERR");break;
    }
}
static bool dispatch(Console *me){
    me->begin=micros();
    if(me->report)report(me);
    else if(me->n && (!me->m || me->jobs[0].g!=REPORT)){
        line(me,&me->jobs[0]);
        for(unsigned i=1;i<me->n;i++)me->jobs[i-1]=me->jobs[i];
        --me->n;
    }else if(me->m){
        me->csv=true;
        if(!me->row){
            trace_started();pin(3,true);
            tx_line("scan_id,row,col,distance_mm,spread_mm,orientation_valid,valid,count");
        }else{
            unsigned i=me->row-1;
            Cell const *c=me->maps[0].copy.cells+i;
            Reading r=describe(c);
            tx_line("%u,%u,%u,%u,%u,%u,%u,%u",c->id,i/3,i%3,r.median,r.spread,c->count!=0,r.valid,c->count);
        }
    }else return false;
    QTimeEvt_rearm(&me->watchdog,MS(50));
    return true;
}
static void queue(Console *me,QEvt const *e){
    if(e->sig==MAP_REQ){
        if(me->m<4){me->maps[me->m++]=*Q_EVT_CAST(Image);}
        else dropped++;
    }else if(me->n<10){
        me->jobs[me->n++]=*Q_EVT_CAST(Msg);
    }else dropped++;
}
static QState ready(Console *me,QEvt const *e){
    if(e->sig==MAP_REQ || e->sig==PRINT){
        queue(me,e);dispatch(me);return Q_TRAN(&sending);
    }
    return Q_SUPER(&QHsm_top);
}
static QState sending(Console *me,QEvt const *e){
    if(e->sig==PRINT || e->sig==MAP_REQ){queue(me,e);return Q_HANDLED();}
    if(e->sig!=TX_DONE && e->sig!=TX_TIMEOUT)return Q_SUPER(&QHsm_top);
    // A delayed completion for the previous line cannot release a live frame.
    if(tx_pending()){
        if(e->sig==TX_TIMEOUT){
            if(micros()-me->begin>=250000u){
                txerr++;
                Q_onError("uart",250);
            }
            QTimeEvt_rearm(&me->watchdog,MS(50));
        }
        return Q_HANDLED();
    }
    add(OUTPUT,micros()-me->begin);
    if(me->reply){reply_pin(false);me->reply=false;}
    if(me->csv && ++me->row==10){
        pin(3,false);me->row=0;add(MAP,micros()-me->maps[0].at);
        for(unsigned i=1;i<me->m;i++)me->maps[i-1]=me->maps[i];
        --me->m;
    }
    me->csv=false;
    if(dispatch(me))return Q_HANDLED();
    QTimeEvt_disarm(&me->watchdog);
    return Q_TRAN(&ready);
}
