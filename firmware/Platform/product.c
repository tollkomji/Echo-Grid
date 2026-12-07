#include "main.h"
#include "bench.h"
#include "grid.h"
#include "schedule.h"
extern volatile int recording;
static SemaphoreHandle_t uart,inputs;
static QueueHandle_t requests,images;
static TaskHandle_t writer;
static unsigned wait_max,posted;
static volatile unsigned map_sent;
static unsigned map_requests;
static bool verified;
typedef struct { Grid g; unsigned at; } MapJob;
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

#define AREA 0x08007000u
static unsigned erases, erase_rc, word, stored, lost;
static bool erase(unsigned page) {
    FLASH_EraseInitTypeDef req={.TypeErase=FLASH_TYPEERASE_PAGES,.Page=14+page,.NbPages=1};
    uint32_t failed;
    ++erases;
    erase_rc=HAL_FLASHEx_Erase(&req,&failed);
    word=*(volatile uint32_t *)(AREA+page*2048);
    return erase_rc==HAL_OK;
}
static bool program(unsigned off,uint64_t data) {
    return HAL_FLASH_Program(FLASH_TYPEPROGRAM_DOUBLEWORD,AREA+off,data)==HAL_OK;
}
static const Store journal={(const uint8_t *)AREA,erase,program};
static Grid grid;
static Selection sel;
static unsigned errors, refused, missed, busy, start_t, txerr;
static Result link=IO_ERROR;
static uint32_t retry;

typedef struct { unsigned n,min,max,sum; } Stat;
enum Metric { ADC_TIME,IMU_TIME,PERIOD,JITTER,LOOP,RANGE,SAVE,MAP,REACT,CMD,OUTPUT,NUM };
static const char *names[]={"adc","imu","period","jitter","loop","echo","save","map","latency","cmd","tx"};
static Stat stats[NUM];
static void add(enum Metric id,unsigned dt) {
    Stat *s=stats+id;
    if (!s->n || dt<s->min) s->min=dt;
    if (dt>s->max) s->max=dt;
    s->n++; s->sum+=dt;
}

typedef struct { char name[12]; uint32_t at; } Request;
static Request q[8];
static volatile unsigned head,tail,ore,dropped,rx;
void USART2_IRQHandler(void) {
    static unsigned len;
    if (USART2->ISR & USART_ISR_ORE) {
        ++ore; USART2->ICR=USART_ICR_ORECF; len=12;
    }
    if (USART2->ISR & USART_ISR_RXNE_RXFNE) {
        char c=USART2->RDR;
        rx++;
        if (c=='\n') {
            GPIOA->ODR^=GPIO_PIN_6;
            unsigned next=(head+1)%8;
            if (len && len<12 && next!=tail) {
                q[head].name[len]=0;
                q[head].at=micros();
                __DMB(); head=next;
                BaseType_t wake=pdFALSE;
                vTaskNotifyGiveFromISR(console,&wake);
                portYIELD_FROM_ISR(wake);
            } else ++dropped;
            len=0;
        } else if (c!='\r' && len<12) q[head].name[len++]=c;
    }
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
static void acquire(void) {
    unsigned a=micros();
    configASSERT(xSemaphoreTakeRecursive(uart,pdMS_TO_TICKS(300)));
    measure_delay(&wait_max,a);
}
void line(const char *f,...) {
    va_list ap;
    if (uart) acquire();
    va_start(ap,f);emit(f,ap);va_end(ap);
    if (uart) xSemaphoreGiveRecursive(uart);
}
static void read_inputs(bool periodic) {
    if (inputs) configASSERT(xSemaphoreTake(inputs,pdMS_TO_TICKS(40)));
    static uint32_t prev;
    uint16_t x=0,y=0;
    Motion m={0};
    uint8_t id=0;
    uint32_t a=micros();
    if (periodic) {
        if (prev) {
            unsigned dt=a-prev;
            add(PERIOD,dt); add(JITTER,dt>20000?dt-20000:20000-dt);
        }
        prev=a;
    }
    Result adc=joystick(&x,&y);
    add(ADC_TIME,micros()-a);
    a=micros();
    // Preserve polling continuity within one transfer. Keep USART and EXTI live.
    if (inputs) vTaskSuspendAll();
    if (link!=OK && (int32_t)(HAL_GetTick()-retry)>=0) {
        link=wake(imu_io,&id);
        retry=HAL_GetTick()+200;
        if(link!=OK) errors++;
    }
    if (link==OK) {
        link=sample(imu_io,&m);
        if(link!=OK) errors++;
    }
    add(IMU_TIME,micros()-a);
    if (inputs) xTaskResumeAll();
    if (periodic || !start_t) select_cell(&sel,adc,x,y,link,&m);
    else if (adc!=OK || link!=OK || !still(&m) || 3*band(y)+band(x)!=sel.cell)
        select_cell(&sel,adc,x,y,link,&m);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5,sel.ready?GPIO_PIN_SET:GPIO_PIN_RESET);
    if (inputs) xSemaphoreGive(inputs);
}

static void scan(uint32_t at) {
    static uint32_t last;
    read_inputs(false);
    acquire();
    unsigned dt=micros()-at;
    bool go=sel.ready && (!last || micros()-last>=65050);
    GPIOA->BSRR=GPIO_PIN_7;
    add(REACT,dt);
    line("SCAN t=%u us=%u go=%u cell=%u",HAL_GetTick(),dt,go,sel.cell);
    GPIOA->BRR=GPIO_PIN_7;
    xSemaphoreGiveRecursive(uart);
    if (!go) {refused++;return;}
    uint8_t cell=sel.cell;
    uint16_t mm=0;
    uint32_t pulse=0;
    last=micros();
    Result result=ping(&pulse,&mm);
    add(RANGE,micros()-last);
    read_inputs(false);
    bool accepted=accept(&grid,cell,&sel,result,mm), ok=false;
    if (accepted) {
        configASSERT(xQueueSend(images,&grid,0));
        configASSERT(ulTaskNotifyTakeIndexed(1,pdTRUE,pdMS_TO_TICKS(300)));
        measure_delay(&switch_worst,posted);
        ok=verified;
    } else refused++;
    line("R id=%u pulse=%u mm=%u code=%u accepted=%u saved=%u",grid.seq,pulse,mm,result,accepted,ok);
}
static void dump(const MapJob *job) {
    recording=1;
    GPIOB->BSRR=GPIO_PIN_3;
    line("scan_id,row,col,distance_mm,spread_mm,orientation_valid,valid,count");
    for (unsigned i=0;i<9;i++) {
        const Cell *c=job->g.cells+i;
        Reading r=describe(c);
        line("%u,%u,%u,%u,%u,%u,%u,%u",c->id,i/3,i%3,r.median,r.spread,c->count!=0,r.valid,c->count);
    }
    GPIOB->BRR=GPIO_PIN_3;
    add(MAP,micros()-job->at);
    map_sent++;
}
static void status(void) {
    line("STATUS t=%u cell=%u ready=%u imu=%u errors=%u reject=%u rx=%u ore=%u drop=%u txerr=%u",
         HAL_GetTick(),sel.cell,sel.ready,link,errors,refused,rx,ore,dropped,txerr);
}
static void report(void) {
    while (map_requests!=map_sent) vTaskDelay(1);
    extern unsigned idle_total(void);
    unsigned idle=idle_total();
    unsigned now=HAL_GetTick();
    busy=(now-start_t)*1000u-idle;
    line("TOTAL t=%u active_us=%u elapsed_ms=%u missed=%u msp=%u saved=%u lost=%u erase=%u rc=%u word=%x",
         now,busy,now-start_t,missed,stack(),stored,lost,erases,erase_rc,word);
    for (unsigned i=0;i<NUM;i++) {
        Stat s=stats[i];
        line("STAT name=%s n=%u min_us=%u avg_us=%u max_us=%u sum=%u",names[i],s.n,s.min,
              s.n?s.sum/s.n:0,s.max,s.sum);
    }
    status();
    line("RESOURCE uart_max=%u",wait_max);
    report_tasks();os_trace();
    line("END t=%u",HAL_GetTick());
}
static void command(Request r) {
    if (!strcmp(r.name,"SCAN")) scan(r.at);
    else if (!strcmp(r.name,"MAP")) {
        MapJob job={grid,r.at};
        if (!xQueueSend(requests,&job,0)) line("ERR map_full");
        else map_requests++;
    }
    else if (!strcmp(r.name,"TASKS") || !strcmp(r.name,"STACK")) report_tasks();
    else if (!strcmp(r.name,"STATS")) report();
    else if (!strcmp(r.name,"STATUS")) status();
    else if (!strcmp(r.name,"OFF") || !strcmp(r.name,"ON")) {
        fault=r.name[1]=='F';
        line("FAULT t=%u off=%u",HAL_GetTick(),fault);
    } else if (!strcmp(r.name,"RELOAD")) {
        Grid boot={0};
        int slot=restore(&journal,&boot);
        line("RELOAD slot_plus1=%u id=%u equal=%u",slot+1,boot.seq,!memcmp(&grid,&boot,sizeof grid));
    } else line("ERR");
}
static void sampler(void *arg) {
    (void)arg;
    TickType_t last=xTaskGetTickCount();
    for (;;) {
        xTaskDelayUntil(&last,pdMS_TO_TICKS(20));
        unsigned late=xTaskGetTickCount()-last;
        unsigned skip=late/pdMS_TO_TICKS(20);
        missed+=skip;
        last+=skip*pdMS_TO_TICKS(20);
        read_inputs(true);
    }
}
static void send_maps(void *arg) {
    (void)arg;
    MapJob job;
    for (;;) {
        if (xQueueReceive(requests,&job,portMAX_DELAY)) dump(&job);
    }
}
static void persist(void *arg) {
    (void)arg;
    Grid image;
    for (;;) {
        if (!xQueueReceive(images,&image,portMAX_DELAY)) continue;
        unsigned a=micros();
        verified=false;
        if (HAL_FLASH_Unlock()==HAL_OK) {
            verified=save(&journal,&image);
            HAL_FLASH_Lock();
        }
        add(SAVE,micros()-a);
        if (verified) stored++; else lost++;
        posted=micros();
        xTaskNotifyGiveIndexed(console,1);
    }
}
static void commands(void *arg) {
    (void)arg;
    HAL_NVIC_SetPriority(USART2_IRQn,2,0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    USART2->CR1|=USART_CR1_RXNEIE_RXFNEIE;
    GPIO_InitTypeDef echo={.Pin=GPIO_PIN_9,.Mode=GPIO_MODE_IT_RISING_FALLING,.Pull=GPIO_PULLDOWN};
    // Local 16-bit differences suffice throughout the 30 ms echo window.
    __HAL_RCC_TIM3_CLK_ENABLE();
    TIM3->PSC=47;
    TIM3->ARR=65535;
    TIM3->EGR=TIM_EGR_UG;
    TIM3->CR1=TIM_CR1_CEN;
    HAL_NVIC_SetPriority(EXTI4_15_IRQn,2,0);
    HAL_GPIO_Init(GPIOA,&echo);
    unsigned seq=0,beat=start_t+5000;
    for (;;) {
        unsigned now=HAL_GetTick();
        if ((int32_t)(now-beat)>=0) {
            beat+=5000;
            line("BEAT n=%u t=%u id=%u lost=%u missed=%u msp=%u",++seq,now,grid.seq,lost,missed,stack());
            continue;
        }
        if (tail==head) {
            ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(beat-now)+1);
            continue;
        }
        unsigned a=micros();
        Request r=q[tail]; __DMB(); tail=(tail+1)%8;
        measure_delay(&irq_worst,r.at);
        command(r);
        add(CMD,micros()-a);
    }
}
static StaticTask_t blocks[4];
static StackType_t sense_stack[224],cmd_stack[400],flash_stack[288],map_stack[256];
static StaticSemaphore_t locks[2];
static StaticQueue_t queues[2];
static MapJob jobs[4];
static Grid next_image;
void bench(void) {
    raw_line("BOOT EchoGrid git=%x t=%u",REV,HAL_GetTick());
    int slot=restore(&journal,&grid);
    raw_line("RESTORE slot_plus1=%u id=%u",slot+1,grid.seq);
    HAL_Delay(80);
#if EXP
    diagnostic();
    os_fault(9910);
#endif
    read_inputs(false);
    status();
    uart=xSemaphoreCreateRecursiveMutexStatic(&locks[0]);
    inputs=xSemaphoreCreateMutexStatic(&locks[1]);
    requests=xQueueCreateStatic(4,sizeof(MapJob),(uint8_t *)jobs,&queues[0]);
    images=xQueueCreateStatic(1,sizeof(Grid),(uint8_t *)&next_image,&queues[1]);
    start_t=HAL_GetTick();
    console=xTaskCreateStatic(commands,"Command",400,0,3,cmd_stack,&blocks[0]);
    writer=xTaskCreateStatic(persist,"Store",288,0,2,flash_stack,&blocks[1]);
    xTaskCreateStatic(sampler,"Inputs",224,0,4,sense_stack,&blocks[2]);
    xTaskCreateStatic(send_maps,"Map",256,0,1,map_stack,&blocks[3]);
    vTaskStartScheduler();
    os_fault(9999);
}
