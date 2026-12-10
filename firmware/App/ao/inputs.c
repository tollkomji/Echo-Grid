#include "app.h"
typedef struct {
    QActive super;
    QTimeEvt cadence,deadline;
    Selection sel;
    unsigned previous,begin,since,started,errors,tx;
    unsigned phase,reg,index;
    int x,y;
    uint8_t data[14];
    bool off,awake,periodic,request,pending,initial;
} Inputs;
static Inputs sensor;
QActive *const inputs=&sensor.super;
static QState waiting(Inputs *me,QEvt const *e);
static QState reading(Inputs *me,QEvt const *e);
static QState fault(Inputs *me,QEvt const *e);
static QState initial(Inputs *me,void const *arg){
    (void)arg;
    me->initial=true;
    QTimeEvt_armX(&me->cadence,1,MS(20));
    return Q_TRAN(&waiting);
}
void init_inputs_ao(void){
    QActive_ctor(inputs,Q_STATE_CAST(&initial));
    QTimeEvt_ctorX(&sensor.deadline,inputs,EXPIRE,0);
    QTimeEvt_ctorX(&sensor.cadence,inputs,TICK,0);
}
static void again(void){QACTIVE_POST(inputs,&step,0);}
static void begin(Inputs *me,bool periodic){
    me->begin=micros();
    me->periodic=periodic;
    if(periodic){
        if(me->previous){
            unsigned dt=me->begin-me->previous;
            add(PERIOD,dt);
            add(JITTER,dt>20000?dt-20000:20000-dt);
        }
        me->previous=me->begin;
    }else me->request=true;
    me->phase=0;
    me->since=now_ms();
    pin(4,true);
    adc_start(0);
    again();
}
static QState waiting(Inputs *me,QEvt const *e){
    switch(e->sig){
    case BUS_ON:case BUS_OFF:me->off=e->sig==BUS_OFF;return Q_HANDLED();
    case TICK:case CHECK:begin(me,e->sig==TICK);return Q_TRAN(&reading);
    default:return Q_SUPER(&QHsm_top);
    }
}
static QState fault(Inputs *me,QEvt const *e){
    if(e->sig==BUS_ON || e->sig==BUS_OFF || e->sig==TICK || e->sig==CHECK)
        return waiting(me,e);
    return Q_SUPER(&QHsm_top);
}
static int16_t pair(uint8_t const *p){return (int16_t)((p[0]<<8)|p[1]);}
static QState finish(Inputs *me,Result result){
    pin(4,false);pin(5,false);
    Motion m={0};
    if(result==OK){
        for(int i=0;i<3;i++){
            m.a[i]=pair(me->data+2*i);
            m.g[i]=pair(me->data+8+2*i);
        }
    }else{
        me->errors++;me->awake=false;
        reset_bus();
    }
    if(me->phase>=2)add(IMU_TIME,micros()-me->started);
    if(me->periodic || result!=OK || !still(&m) || 3*band(me->y)+band(me->x)!=me->sel.cell)
        select_cell(&me->sel,me->phase<2?TIMEOUT:OK,me->x,me->y,result,&m);
    lamp(me->sel.ready);
    Msg *p=Q_NEW(Msg,SAMPLE);
    p->a=me->sel.cell;p->b=me->sel.ready;p->c=result;p->d=me->errors;
    p->f=me->request;p->g=me->initial;
    me->initial=me->request=false;
    QACTIVE_POST(control,&p->super,0);
    if(me->pending){me->pending=false;begin(me,false);return Q_HANDLED();}
    if(result!=OK)return Q_TRAN(&fault);
    return Q_TRAN(&waiting);
}
static const uint8_t registers[]={0x75,0x6b,0x1b,0x1c,0x3b};
static void address(Inputs *me){
    me->phase=2;me->index=0;me->since=now_ms();
    reg_start(me->off,me->reg>0 && me->reg<4);
}
static QState reading(Inputs *me,QEvt const *e){
    switch(e->sig){
    case BUS_ON:case BUS_OFF:me->off=e->sig==BUS_OFF;return Q_HANDLED();
    case BURST:
        if(me->phase==6 && me->reg==4){
            QTimeEvt_disarm(&me->deadline);
            for(unsigned i=0;i<14;i++)me->data[i]=Q_EVT_CAST(Msg)->bytes[i];
            me->phase=7;again();
        }
        return Q_HANDLED();
    case EXPIRE:
        if(me->phase==6 && me->reg==4)return finish(me,TIMEOUT);
        return Q_HANDLED();
    case CHECK:me->pending=true;return Q_HANDLED();
    case TICK:missed++;return Q_HANDLED();
    case STEP:break;
    default:return Q_SUPER(&QHsm_top);
    }
    if(now_ms()-me->since>=12)return finish(me,TIMEOUT);
    int v;
    switch(me->phase){
    case 0:case 1:
        v=adc_value();
        if(v<0)break;
        if(me->phase==0){me->x=v;adc_start(1);me->phase=1;break;}
        me->y=v;
        pin(4,false);add(ADC_TIME,micros()-me->begin);
        pin(5,true);me->started=micros();
        me->reg=me->awake?4:0;address(me);break;
    case 2:
        v=reg_step(0,registers[me->reg]);
        if(v==-2)return finish(me,NACK);
        if(v==0){me->tx=timer();me->phase=(me->reg && me->reg<4)?3:4;}
        break;
    case 3:
        if((uint16_t)(timer()-me->tx)>=230 && reg_step(0,0)==0)me->phase=4;
        break;
    case 4:case 7:
        v=reg_step(1,0);
        if(v==-2)return finish(me,NACK);
        if(v==0){me->phase++;me->tx=timer();}
        break;
    case 5:
        if((uint16_t)(timer()-me->tx)<35)break;
        if(me->reg && me->reg<4){me->reg++;address(me);}
        else{
            me->phase=6;
            if(me->reg==4){
                QTimeEvt_armX(&me->deadline,MS(6)+1,0);
                read_start(14);
                return Q_HANDLED();
            }
            read_start(1);
        }
        break;
    case 6:
        if(me->reg==4)break;
        v=reg_step(2,0);
        if(v==-2)return finish(me,NACK);
        if(v>=0){
            me->data[me->index++]=v;
            if(me->index==(me->reg?14u:1u))me->phase=7;
        }
        break;
    case 8:
        if((uint16_t)(timer()-me->tx)<35)break;
        if(me->reg==4){me->awake=true;return finish(me,OK);}
        if(me->data[0]!=0x68)return finish(me,WRONG_ID);
        me->reg++;address(me);break;
    }
    again();return Q_HANDLED();
}
