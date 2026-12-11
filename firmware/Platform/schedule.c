#include "main.h"
#include "bench.h"
#include "schedule.h"
extern UART_HandleTypeDef huart2;
extern void KernelTick(void);
static volatile int running;
volatile unsigned ticks, tick_counts, switches, tick_peak;
unsigned irq_worst, switch_worst;


void vPortSetupTimerInterrupt(void) {
    // Keep HAL at 1 kHz for both kernel tick settings.
    running=1;
}

void clock_tick(void) {
    static unsigned phase;
    HAL_IncTick();
    if (running && ++phase>=1000/RATE) {
        phase=0;
        unsigned start=SysTick->VAL;
        KernelTick();
        unsigned delta=(start+48000-SysTick->VAL)%48000;
        ticks++;
        tick_counts+=(delta+24)/48;
        if (delta>tick_peak) tick_peak=delta;
    }
}
void os_fault(unsigned n) {
    __disable_irq();
    raw_line("FATAL n=%u t=%u",n,HAL_GetTick());
    for (;;) {}
}
void vApplicationStackOverflowHook(TaskHandle_t task,char *name) {
    (void)task;(void)name;
    os_fault(9003);
}
void vApplicationMallocFailedHook(void) { os_fault(9006); }

typedef struct { uint32_t t; void *task; } Switch;
static Switch window[32];
static unsigned cursor;
volatile int recording;
static unsigned sw_start,dispatch_time;
void trace_started(void){recording=1;}
void switch_begin(void) { sw_start=SysTick->VAL; }
void switched(void *who) {
    if (switches) dispatch_time+=((sw_start+48000-SysTick->VAL)%48000+24)/48;
    switches++;
    if (recording && cursor<32) {
        window[cursor++]=(Switch){micros(),who};
    }
}
void measure_delay(unsigned *max,unsigned start) {
    unsigned dt=micros()-start;
    if (dt>*max) *max=dt;
}
static TaskStatus_t snapshot[8];
unsigned idle_total(void) {
    unsigned n=uxTaskGetSystemState(snapshot,8,NULL);
    for (unsigned i=0;i<n;i++) {
        if (snapshot[i].xHandle==xTaskGetIdleTaskHandle()) return snapshot[i].ulRunTimeCounter;
    }
    return 0;
}
#include "ao/app.h"
extern unsigned peaks[5];
bool diagnostic_line(unsigned i){
    static unsigned count;
    if(!i){
        configRUN_TIME_COUNTER_TYPE duration=0;
        count=uxTaskGetSystemState(snapshot,8,&duration);
        recording=0;
        tx_line("OS rate=%u ticks=%u tick_us=%u peak_cycles=%u sw=%u dispatch_us=%u notify_max=%u irq_max=%u runtime=%u heap=0",
                RATE,ticks,tick_counts,tick_peak,switches,dispatch_time,switch_worst,irq_worst,duration);
    }else if(i<=count){
        TaskStatus_t *s=snapshot+i-1;
        tx_line("TASKS name=%s pri=%u us=%u free_words=%u",s->pcTaskName,s->uxCurrentPriority,
            s->ulRunTimeCounter,s->usStackHighWaterMark);
    }else if(i==count+1){
        tx_line("QSTAT Inputs=%u Control=%u Store=%u Console=%u irq_free=%u small_free=%u image_free=%u",
            peaks[4],peaks[3],peaks[2],peaks[1],QF_getPoolMin(1),QF_getPoolMin(2),QF_getPoolMin(3));
    }else if(i-count-2<cursor){
        Switch *s=window+(i-count-2);
        tx_line("CTX us=%u task=%s",s->t,pcTaskGetName(s->task));
    }else return false;
    return true;
}
