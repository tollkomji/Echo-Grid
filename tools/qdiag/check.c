// Deliberately isolated counterexamples. CASE selects a test, never a product mode.
#include "main.h"
#include "bench.h"
#include "schedule.h"
#include "qpc.h"
enum { RELEASE=Q_USER_SIG, WRITE, REQUEST, DONE, LOAD_CPU, POLL, ALARM,
       TIMEOUT_SIG, CHUNK, STOP, FILL, MEASURE, BUSY, LATE };
typedef struct { QEvt super; unsigned id; } Request;
typedef struct {QActive super;QTimeEvt te;unsigned n,at;} Worker;
static Worker unit[4];
#define LOGGER (&unit[0].super)
#define MID (&unit[1].super)
#define SENSOR (&unit[2].super)
#define BUS (&unit[3].super)
static const QEvt release=QEVT_INITIALIZER(RELEASE),write=QEVT_INITIALIZER(WRITE),
    req=QEVT_INITIALIZER(REQUEST),done=QEVT_INITIALIZER(DONE),cpu=QEVT_INITIALIZER(LOAD_CPU),
    alarm=QEVT_INITIALIZER(ALARM),timeout=QEVT_INITIALIZER(TIMEOUT_SIG),
    chunk=QEVT_INITIALIZER(CHUNK),fill=QEVT_INITIALIZER(FILL),
    stop=QEVT_INITIALIZER(STOP),busy=QEVT_INITIALIZER(BUSY),late=QEVT_INITIALIZER(LATE);
static unsigned peaks[4],waits[30],start,period,last,jitter,skip,maximum,completed,
    reports,loss,injected,alarmDelay,finishTime,until,stopDelay,seen,logged;
static volatile unsigned sink;
static StaticSemaphore_t mem;
static SemaphoreHandle_t gate;
static void spin(unsigned time){
    unsigned a=micros();
    while(micros()-a<time)++sink;
}
void queue_peak(void const *q,unsigned n){
    for(int i=0;i<4;i++)if(q==unit[i].super.eQueue && peaks[i]<n)peaks[i]=n;
}
void echo_irq(void){}
void QF_onStartup(void){
    if(CASE==3 || CASE==4){
        HAL_NVIC_SetPriority(USART2_IRQn,2,0);HAL_NVIC_EnableIRQ(USART2_IRQn);
        USART2->CR1|=USART_CR1_RXNEIE_RXFNEIE;
    }
}
void USART2_IRQHandler(void){
    static char first;
    BaseType_t woken=pdFALSE;
    if(USART2->ISR&USART_ISR_RXNE_RXFNE){
        char c=USART2->RDR;
        if(c=='\n'){
            if(first=='M')QACTIVE_POST_FROM_ISR(LOGGER,&write,&woken,0);
            if(first=='S')QACTIVE_POST_FROM_ISR(MID,&cpu,&woken,0);
            first=0;
        }else if(!first && c!='\r')first=c;
    }
    portYIELD_FROM_ISR(woken);
}
void vApplicationTickHook(void){
    static unsigned ms;
    BaseType_t w=pdFALSE;
    QTIMEEVT_TICK_FROM_ISR(0U,&w,0);
    ms++;
#define SEND(a,e) QACTIVE_POST_FROM_ISR(a,&e,&w,0)
    if((CASE==1 || CASE==2) && ms>=100 && ms<=970 && ms%30==10)SEND(LOGGER,write);
    if((CASE==3 || CASE==4) && ms%20==0 && ms<=65000)SEND(SENSOR,release);
    if(CASE==7 && ms>100 && ms<=700 && ms%20==0)SEND(SENSOR,release);
    if(ms==100){
        if(CASE==5 || CASE==6)SEND(LOGGER,write);
        if(CASE==8 || CASE==9){SEND(LOGGER,chunk);}
        if(CASE==10 || CASE==11){
            for(unsigned i=0;i<50;i++){
                if(CASE==10){SEND(LOGGER,fill);}
                else if(!QACTIVE_POST_X_FROM_ISR(LOGGER,&fill,1,&w,0))loss++;
            }
        }
        if(CASE==12 || CASE==13){
            for(unsigned i=0;i<2;i++){
                Request *p;
                Q_NEW_X_FROM_ISR(p,Request,0,REQUEST);
                if(p){p->id=i;QACTIVE_POST_FROM_ISR(BUS,&p->super,&w,0);}
                else loss++;
                if(CASE==12)break;
            }
        }
        if(CASE==14 || CASE==15)SEND(SENSOR,busy);
        if(CASE==16)SEND(MID,chunk);
    }
    if(ms==105){
        injected=micros();
        if(CASE==5 || CASE==6){SEND(LOGGER,alarm);}
        if(CASE==8 || CASE==9){SEND(LOGGER,timeout);}
        if(CASE==16)SEND(MID,timeout);
    }
    if((CASE==8 || CASE==9) && ms==180)SEND(MID,cpu);
    if((CASE==8 || CASE==9) && ms==185){injected=micros();SEND(MID,alarm);}
    if((CASE==5 || CASE==6) && ms>=102 && ms<120 && !(ms%2))SEND(LOGGER,fill);
    if(CASE==16 && ms==130)SEND(MID,late);
    if(CASE==16 && ms==160)SEND(MID,chunk);
    if(CASE==16 && ms==180)SEND(MID,late);
    if(ms==((CASE==3 || CASE==4)?65060u:1100u))SEND(LOGGER,stop);
    portYIELD_FROM_ISR(w);
}
static void complete(void){
    unsigned dt=micros()-start;
    if(dt>maximum)maximum=dt;
    if(completed<30)waits[completed]=dt;
    completed++;
}
static void fire(void){
    unsigned a=micros();
    if(last){
        unsigned d=a-last;
        unsigned target=CASE<3?30000:20000;
        unsigned j=d>target?d-target:target-d;
        if(j>jitter)jitter=j;
        if(d>=target*2)skip+=d/target-1;
    }
    last=a;period++;
    start=micros();
    if(CASE==1 || CASE==3){
        configASSERT(xSemaphoreTake(gate,100));
        complete();xSemaphoreGive(gate);
    }else QACTIVE_POST(BUS,&req,0);
}
static void operation(void){
    reports++;
    if(CASE<=4){
        if(CASE==1 || CASE==3)configASSERT(xSemaphoreTake(gate,0));
        if(CASE==2 || CASE==4)QACTIVE_POST(BUS,&write,0);
        if(CASE<3){
            vTaskSuspendAll();QACTIVE_POST(SENSOR,&release,0);QACTIVE_POST(MID,&cpu,0);
            xTaskResumeAll();
        }
        if(CASE==1 || CASE==3){spin(4000);xSemaphoreGive(gate);}
    }else{
        start=micros();
        if(CASE==6){
            while(micros()-start<30000)vTaskDelay(1);
            finishTime=micros()-start;
        }else QTimeEvt_armX(&unit[0].te,1,1);
    }
}
static void result(void){
    if(CASE<3)for(unsigned i=0;i<completed && i<30;i++)raw_line("WAIT i=%u us=%u",i,waits[i]);
    raw_line("DIAG id=%u t=%u requests=%u done=%u writes=%u wait=%u jitter=%u missed=%u",
        CASE,HAL_GetTick(),period,completed,reports,maximum,jitter,skip);
    raw_line("PEAK sensor=%u logger=%u bus=%u loss=%u fill=%u alarm=%u finish=%u stop=%u",
        peaks[2],peaks[0],peaks[3],loss,logged,alarmDelay,finishTime,stopDelay);
    raw_line("END ignored=%u next_done=%u",seen,until);
}
static void hog(Worker *me){
    static TaskStatus_t snap[5];
    static unsigned initial[5];
    if(!me->n){
        uxTaskGetSystemState(snap,5,NULL);
        for(int i=0;i<5;i++)initial[snap[i].uxCurrentPriority]=snap[i].ulRunTimeCounter;
        me->at=micros();
        QACTIVE_POST(LOGGER,&fill,0);
    }
    ++me->n;
    if(micros()-me->at<200000){QACTIVE_POST(SENSOR,&busy,0);return;}
    uxTaskGetSystemState(snap,5,NULL);
    raw_line("STARVE us=%u events=%u",micros()-me->at,me->n);
    for(int i=0;i<5;i++)raw_line("WINDOW %s us=%u",snap[i].pcTaskName,
        snap[i].ulRunTimeCounter-initial[snap[i].uxCurrentPriority]);
}
__attribute__((noinline)) static void exhaust(void){
    volatile unsigned buf[96];
    for(unsigned i=0;i<96;i++)buf[i]=i;
    QACTIVE_POST(BUS,&fill,0);
    sink=buf[17];
}
static QState inactive(Worker *me,QEvt const *e);
static QState active(Worker *me,QEvt const *e){
    if(e->sig==TIMEOUT_SIG)return Q_TRAN(&inactive);
    if(e->sig==LATE){until++;return Q_TRAN(&inactive);}
    return Q_SUPER(&QHsm_top);
}
static QState inactive(Worker *me,QEvt const *e){
    switch(e->sig){
    case WRITE:
        if(&me->super==BUS)spin(200);
        else operation();
        break;
    case RELEASE:fire();break;
    case REQUEST:
        if(CASE==12){
            Request *second=Q_NEW(Request,REQUEST);
            QACTIVE_POST(LOGGER,&second->super,0);
        }else if(CASE!=13){
            if(CASE==7)vTaskDelay(5);
            spin(200);QACTIVE_POST(SENSOR,&done,0);
        }else logged++;
        break;
    case DONE:complete();break;
    case LOAD_CPU:spin(CASE==9?30000:CASE==8?1000:CASE<3?12000:2000);break;
    case POLL:
        if(micros()-start>=30000){QTimeEvt_disarm(&me->te);finishTime=micros()-start;}
        break;
    case ALARM:alarmDelay=micros()-injected;break;
    case CHUNK:
        if(CASE==16)return Q_TRAN(&active);
        if(!me->n){
            spin(CASE==9?30000:1000);
            if(CASE==8)QACTIVE_POST(LOGGER,&chunk,0);
        }
        break;
    case TIMEOUT_SIG:me->n=1;stopDelay=micros()-injected;break;
    case FILL:logged++;break;
    case STOP:result();break;
    case BUSY:if(CASE==14)exhaust();else hog(me);break;
    case LATE:seen++;break;
    default:return Q_SUPER(&QHsm_top);
    }
    return Q_HANDLED();
}
static QState init(Worker *me,void const *par){
    (void)par;return Q_TRAN(&inactive);
}
void bench(void){
    static StackType_t stacks[4][320];
    static QEvtPtr queues[4][16];
    static QF_MPOOL_EL(Request) pool[1];
    static char const *names[]={"Logger","Middle","Sensor","Bus"};
    raw_line("BOOT test=%u git=%x",CASE,REV);
    QF_init();QF_poolInit(pool,sizeof pool,sizeof pool[0]);
    if(CASE==1 || CASE==3)gate=xSemaphoreCreateMutexStatic(&mem);
    for(unsigned i=0;i<4;i++){
        QActive *a=&unit[i].super;
        QActive_ctor(a,Q_STATE_CAST(&init));
        QTimeEvt_ctorX(&unit[i].te,a,POLL,0);
        QActive_setAttr(a,TASK_NAME_ATTR,names[i]);
        unsigned cut=CASE==14 && i==2 ?240:0;
        QActive_start(a,i+1,queues[i],16,stacks[i]+cut,(320-cut)*4,NULL);
    }
    QF_run();
}
