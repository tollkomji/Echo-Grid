#include "main.h"
#include "bench.h"
#include "grid.h"
#include "schedule.h"
extern volatile int recording;
#include <string.h>
#include <stdarg.h>

extern UART_HandleTypeDef huart2;
extern uint32_t _estack, _Min_Stack_Size;
static uint32_t *bottom(void) {
    return (uint32_t *)((uintptr_t)&_estack-(uintptr_t)&_Min_Stack_Size);
}
void paint(void) {
    for (volatile uint32_t *p=bottom();p<(uint32_t *)__get_MSP()-16;p++)
        *p=0x5374414b;
}
static unsigned stack(void) {
    uint32_t *p=bottom();
    while (p<&_estack && *p==0x5374414b) ++p;
    return (uintptr_t)&_estack-(uintptr_t)p;
}

typedef struct { unsigned n,min,max,sum; } Stat;
enum Metric { ADC_TIME,IMU_TIME,PERIOD,JITTER,LOOP,RANGE,SAVE,MAP,REACT,CMD,OUTPUT,NUM };
static const char *names[]={"adc","imu","period","jitter","loop","echo","save","map","latency","cmd","tx"};
static unsigned txerr;
static Stat stats[NUM];
static void add(enum Metric id,unsigned dt) {
    Stat *s=stats+id;
    if (!s->n || dt<s->min) s->min=dt;
    if (dt>s->max) s->max=dt;
    s->n++; s->sum+=dt;
}

// Only unsigned fields, strings and a fixed-width revision. No heap.
static void emit(const char *f,va_list ap) {
    char buf[180];
    unsigned n=0;

    while (*f && n<sizeof buf-2) {
        if (*f!='%') { buf[n++]=*f++; continue; }
        char fmt=*++f; f++;
        if (fmt=='s') {
            const char *s=va_arg(ap,const char *);
            while (*s && n<sizeof buf-2) buf[n++]=*s++;
        } else {
            unsigned x=va_arg(ap,unsigned),base=fmt=='x'?16:10,k=0;
            char digits[10];
            do { digits[k++]="0123456789abcdef"[x%base]; x/=base; }
            while (x || (base==16 && k<8));
            while (k && n<sizeof buf-2) buf[n++]=digits[--k];
        }
    }

    buf[n++]='\r';buf[n++]='\n';
    unsigned a=micros();
    if (HAL_UART_Transmit(&huart2,(uint8_t *)buf,n,50)!=HAL_OK) txerr++;
    add(OUTPUT,micros()-a);
}
void raw_line(const char *f,...) {
    va_list ap;
    va_start(ap,f);emit(f,ap);va_end(ap);
}
#include "qpc.h"
void line(const char *f,...) {
    va_list ap;
    va_start(ap,f);emit(f,ap);va_end(ap);
}
void vApplicationTickHook(void) {
    BaseType_t woken=pdFALSE;
    QTIMEEVT_TICK_FROM_ISR(0U,&woken,0);
    portYIELD_FROM_ISR(woken);
}
void QF_onStartup(void) {}
void QF_onCleanup(void) {}
Q_NORETURN Q_onError(char const *module,int_t id) {
    __disable_irq();
    raw_line("ASSERT module=%s id=%u",module,id);
    NVIC_SystemReset();
}
static QActive acts[4];
static QTimeEvt timer;
static QState check(QActive *me,QEvt const *e) {
    (void)me;
    if(e->sig==Q_USER_SIG){report_tasks();return Q_HANDLED();}
    return Q_SUPER(&QHsm_top);
}
static QState init(QActive *me,void const *arg) {
    (void)arg;
    if(me==acts) QTimeEvt_armX(&timer,100,0);
    return Q_TRAN(&check);
}
void bench(void) {
    static StackType_t stk[4][300];
    static QEvtPtr qs[4][6];
    static const char *namesAO[]={"Console","Store","Control","Inputs"};
    raw_line("BOOT Probe git=%x",REV);
    QF_init();
    for(unsigned i=0;i<4;i++){
        QActive_ctor(acts+i,Q_STATE_CAST(&init));
        if(!i)QTimeEvt_ctorX(&timer,acts,Q_USER_SIG,0);
        QActive_setAttr(acts+i,TASK_NAME_ATTR,namesAO[i]);
        QActive_start(acts+i,i+1,qs[i],6,stk[i],sizeof stk[i],NULL);
    }
    QF_run();
}
