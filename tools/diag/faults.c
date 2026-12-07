#include "schedule.h"
#include "bench.h"
#include "main.h"

// Isolated, finite diagnostic targets. No sensor data enter the product.
static StackType_t a[320],b[320],c[320];
static StaticTask_t tcbs[3];
static TaskHandle_t high,mid,low;
static StaticSemaphore_t gate_mem;
static SemaphoreHandle_t gate;
static unsigned blocked[30];
static volatile unsigned work;

static void spin(unsigned us) {
    unsigned start=micros();
    do { ++work; } while (micros()-start<us);
}
static void medium(void *arg) {
    (void)arg;
    for (;;) { ulTaskNotifyTake(pdTRUE,portMAX_DELAY); spin(12000); }
}
static void urgent(void *arg) {
    (void)arg;
    for (unsigned i=0;i<30;i++) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        unsigned t=micros();
        configASSERT(xSemaphoreTake(gate,pdMS_TO_TICKS(100)));
        blocked[i]=micros()-t;
        xSemaphoreGive(gate);
    }
    vTaskSuspend(NULL);
}
static void holder(void *arg) {
    (void)arg;
    for (unsigned i=0;i<30;i++) {
        configASSERT(xSemaphoreTake(gate,0));
        xTaskNotifyGive(high);
        xTaskNotifyGive(mid);
        spin(4000);
        xSemaphoreGive(gate);
        vTaskDelay(2);
    }
    for (unsigned i=0;i<30;i++) raw_line("WAIT type=%u i=%u us=%u",EXP,i,blocked[i]);
    raw_line("DONE");
    vTaskSuspend(NULL);
}
static void tiny(void *arg) {
    (void)arg;
    volatile uint32_t pad[96];
    for (unsigned i=0;i<96;i++) pad[i]=0xbeba0000+i;
    vTaskDelay(2);
    raw_line("RESUME guard=%x pad=%x",a[239],pad[95]);
    vTaskSuspend(NULL);
}
static void starving(void *arg) {
    (void)arg;
    TaskStatus_t before[4],after[4];
    unsigned n=uxTaskGetSystemState(before,4,NULL);
    unsigned t=micros();
    spin(200000);
    unsigned elapsed=micros()-t;
    uxTaskGetSystemState(after,4,NULL);
    raw_line("STARVE elapsed=%u",elapsed);
    for(unsigned i=0;i<n;i++) {
        for(unsigned k=0;k<n;k++) if (after[k].xHandle==before[i].xHandle)
            raw_line("WINDOW name=%s delta=%u",before[i].pcTaskName,
                     after[k].ulRunTimeCounter-before[i].ulRunTimeCounter);
    }
    vTaskDelay(10);
    n=uxTaskGetSystemState(after,4,NULL);
    for(unsigned k=0;k<n;k++) raw_line("AFTER name=%s us=%u",after[k].pcTaskName,after[k].ulRunTimeCounter);
    vTaskSuspend(NULL);
}
static void low_task(void *arg) {
    (void)arg;
    spin(2000);
    vTaskSuspend(NULL);
}
static void flood(void *arg) {
    (void)arg;
    static StaticQueue_t control;
    static unsigned items[4];
    QueueHandle_t q=xQueueCreateStatic(4,sizeof(unsigned),(uint8_t *)items,&control);
    unsigned lost=0;
    for(unsigned i=0;i<40;i++) if (!xQueueSend(q,&i,0)) lost++;
    unsigned t=micros();
    unsigned sent=xQueueSend(q,&lost,pdMS_TO_TICKS(5));
    unsigned dt=micros()-t,n=0,item;
    while(xQueueReceive(q,&item,0)) { configASSERT(item==n); ++n; }
    raw_line("FLOOD n=40 consumed=%u dropped=%u timed_send=%u wait_us=%u",n,lost,sent,dt);
    vTaskSuspend(NULL);
}
_Noreturn void diagnostic(void) {
    raw_line("TEST exp=%u",EXP);
    if (EXP==1 || EXP==2) {
        if (EXP==1) gate=xSemaphoreCreateMutexStatic(&gate_mem);
        else {gate=xSemaphoreCreateBinaryStatic(&gate_mem);xSemaphoreGive(gate);}
        high=xTaskCreateStatic(urgent,"High",320,0,4,a,tcbs);
        mid=xTaskCreateStatic(medium,"Medium",320,0,3,b,tcbs+1);
        low=xTaskCreateStatic(holder,"Holder",320,0,1,c,tcbs+2);
    } else if (EXP==3 || EXP==4) {
        // 80 words in the kernel. Another 240 words below are a physical guard.
        a[239]=0xcafebabe;
        xTaskCreateStatic(tiny,"Small",80,0,2,a+240,tcbs);
    } else if (EXP==5) {
        high=xTaskCreateStatic(starving,"Busy",320,0,4,a,tcbs);
        low=xTaskCreateStatic(low_task,"Low",320,0,1,b,tcbs+1);
    } else if (EXP==6) {
#if EXP==6
        raw_line("HEAP bytes=%u request=1024",configTOTAL_HEAP_SIZE);
        QueueHandle_t q=xQueueCreate(256,4);
        raw_line("CREATED ok=%u",q!=NULL);
#endif
    } else if (EXP==7) {
        xTaskCreateStatic(flood,"Flood",320,0,2,a,tcbs);
    }
    vTaskStartScheduler();
    os_fault(9911);
    for (;;) {}
}
