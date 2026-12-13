#include "main.h"
#include "bench.h"
#include "grid.h"
#include "schedule.h"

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
unsigned stack_peak(void) {
    uint32_t *p=bottom();
    while (p<&_estack && *p==0x5374414b) ++p;
    return (uintptr_t)&_estack-(uintptr_t)p;
}

#include "ao/app.h"
Stat stats[NUM];
unsigned missed,stored,lost,start_t,uart_max,bus_max;
volatile unsigned ore,dropped,rx;
void add(enum Metric id,unsigned dt) {
    Stat *s=stats+id;
    if (!s->n || dt<s->min) s->min=dt;
    if (dt>s->max) s->max=dt;
    s->n++; s->sum+=dt;
}

// Only unsigned fields, strings and a fixed-width revision. No heap.
static char buf[180];
static void emit(const char *f,va_list ap) {
    unsigned n=0;

    while (*f && n<sizeof buf-3) {
        if (*f!='%') { buf[n++]=*f++; continue; }
        char fmt=*++f; f++;
        if (fmt=='s') {
            const char *s=va_arg(ap,const char *);
            while (*s && n<sizeof buf-3) buf[n++]=*s++;
        } else {
            unsigned x=va_arg(ap,unsigned),base=fmt=='x'?16:10,k=0;
            char digits[10];
            do { digits[k++]="0123456789abcdef"[x%base]; x/=base; }
            while (x || (base==16 && k<8));
            while (k && n<sizeof buf-3) buf[n++]=digits[--k];
        }
    }

    buf[n++]='\r';buf[n++]='\n';
    buf[n]=0;
}
void vApplicationTickHook(void) {
    BaseType_t woken=pdFALSE;
    QTIMEEVT_TICK_FROM_ISR(0U,&woken,0);
    portYIELD_FROM_ISR(woken);
}
void QF_onStartup(void) {
    HAL_NVIC_SetPriority(USART2_IRQn,2,0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    USART2->CR1|=USART_CR1_RXNEIE_RXFNEIE;
}
void QF_onCleanup(void) {}
Q_NORETURN Q_onError(char const *module,int_t id) {
    __disable_irq();
    raw_line("ASSERT module=%s id=%u",module,id);
    NVIC_SystemReset();
}
void raw_line(const char *fmt,...){
    va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);
    HAL_UART_Transmit(&huart2,(uint8_t *)buf,strlen(buf),50);
}
// The BSP frame is immutable from enabling TXE until the completion event.
void tx_line(const char *fmt,...){
    va_list ap;va_start(ap,fmt);emit(fmt,ap);va_end(ap);
    USART2->CR1|=USART_CR1_TXEIE_TXFNFIE;
}
bool tx_pending(void){
    return (USART2->CR1&USART_CR1_TXEIE_TXFNFIE)!=0;
}
void USART2_IRQHandler(void){
    static char in[12];
    static unsigned len,pos;
    BaseType_t wake=pdFALSE;
    unsigned flags=USART2->ISR;
    if(flags&USART_ISR_ORE){ore++;USART2->ICR=USART_ICR_ORECF;len=12;}
    if(flags&USART_ISR_RXNE_RXFNE){
        char c=USART2->RDR;rx++;
        if(c=='\n'){
            GPIOA->ODR^=GPIO_PIN_6;
            unsigned at=micros();
            Incoming *p=NULL;
            if(len && len<12)Q_NEW_X_FROM_ISR(p,Incoming,2,LINE);
            if(p){
                in[len]=0;memcpy(p->text,in,len+1);p->at=at;
                if(!QACTIVE_POST_X_FROM_ISR(control,&p->super,3,&wake,0))dropped++;
            }else dropped++;
            len=0;
        }else if(c!='\r' && len<12)in[len++]=c;
    }
    if((flags&USART_ISR_TXE_TXFNF) && (USART2->CR1&USART_CR1_TXEIE_TXFNFIE)){
        if(buf[pos])USART2->TDR=buf[pos++];
        else{
            pos=0;USART2->CR1&=~USART_CR1_TXEIE_TXFNFIE;
            QACTIVE_POST_FROM_ISR(uart,&tx_done,&wake,0);
        }
    }
    portYIELD_FROM_ISR(wake);
}
QEvt const step=QEVT_INITIALIZER(STEP),check=QEVT_INITIALIZER(CHECK),
    tx_done=QEVT_INITIALIZER(TX_DONE),drop_trig=QEVT_INITIALIZER(DROP_TRIG);
unsigned peaks[5];
static QActive *owners[5];
void queue_peak(const void *q,unsigned used){
    for(unsigned i=1;i<=4;i++)
        if(owners[i] && owners[i]->eQueue==q && peaks[i]<used)peaks[i]=used;
}
static QF_MPOOL_EL(Incoming) arrivals[10];
static QF_MPOOL_EL(Msg) packets[20];
static QF_MPOOL_EL(Image) images[6];
#define START(obj,caption,p,n,words) do { \
    static QEvtPtr q[n];static StackType_t stk[words]; \
    QActive_setAttr(obj,TASK_NAME_ATTR,caption); \
    QActive_start(obj,p,q,n,stk,sizeof stk,&initial);owners[p]=obj; \
} while(0)
void bench(void){
    Grid initial={0};
    raw_line("BOOT EchoGrid git=%x t=%u",REV,HAL_GetTick());
    int slot=load_grid(&initial);
    raw_line("RESTORE slot_plus1=%u id=%u",slot+1,initial.seq);
    HAL_Delay(80);
    GPIO_InitTypeDef echo={.Pin=GPIO_PIN_9,.Mode=GPIO_MODE_IT_RISING_FALLING,.Pull=GPIO_PULLDOWN};
    __HAL_RCC_TIM3_CLK_ENABLE();TIM3->PSC=47;TIM3->ARR=65535;
    TIM3->EGR=TIM_EGR_UG;TIM3->CR1=TIM_CR1_CEN;
    HAL_NVIC_SetPriority(EXTI4_15_IRQn,2,0);HAL_GPIO_Init(GPIOA,&echo);
    ADC1->CR|=ADC_CR_ADEN;
    QF_init();
    QF_poolInit(arrivals,sizeof arrivals,sizeof arrivals[0]);
    QF_poolInit(packets,sizeof packets,sizeof packets[0]);
    QF_poolInit(images,sizeof images,sizeof images[0]);
    init_inputs_ao();init_control();init_store();init_uart();
    START(uart,"Console",1,16,216);
    START(store,"Store",2,5,192);
    START(control,"Control",3,14,184);
    START(inputs,"Inputs",4,6,168);
    start_t=now_ms();
    QF_run();
}
