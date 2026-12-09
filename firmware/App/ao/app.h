#pragma once
#include "qpc.h"
#include "grid.h"

enum Signal {
    TICK=Q_USER_SIG, CHECK, STEP, SAMPLE, BUS_ON, BUS_OFF, EDGE, EXPIRE,
    LINE, BEAT, MAP_REQ, SAVE_REQ, SAVED, LOAD, LOADED, PRINT, TX_DONE,
    DROP_TRIG, NEXT
};
enum Output { STATE, SCAN, READING, RELOAD, FAULT, HEART, REPORT, INVALID_CMD, FULL };
typedef struct {
    QEvt super;
    unsigned at;
    union {
        char text[12];
        struct { unsigned a,b,c,d,f,g; };
    };
} Msg;
typedef struct { QEvt super; unsigned at; Grid copy; } Image;
enum Metric { ADC_TIME,IMU_TIME,PERIOD,JITTER,LOOP,RANGE,SAVE,MAP,REACT,CMD,OUTPUT,NUM };
typedef struct { unsigned n,min,max,sum; } Stat;
#define MS(n) (((n)*RATE+999u)/1000u)
extern QActive *const inputs,*const control,*const store,*const uart;
extern QEvt const step,check,tx_done,drop_trig,next;
void init_inputs_ao(void);
void init_control(Grid const *g);
void init_store(void);
void init_uart(void);
void add(enum Metric id,unsigned dt);
extern Stat stats[NUM];
extern unsigned missed,stored,lost,erases,erase_rc,word,start_t,uart_max,bus_max;
extern volatile unsigned dropped,ore,rx;
extern volatile int recording;
uint32_t micros(void);
unsigned stack_peak(void);
void measure_delay(unsigned *max,unsigned start);
extern unsigned irq_worst,switch_worst;
void tx_line(const char *fmt,...);
bool diagnostic_line(unsigned i);
void adc_start(unsigned channel);
int adc_value(void);
void reg_start(bool off,bool wr);
int reg_step(unsigned phase,unsigned byte);
void read_start(unsigned n);
void reset_bus(void);
void pin(unsigned n,bool high);
void trigger_level(bool on);
unsigned timer(void);
int load_grid(Grid *out);
bool start_write(unsigned off,const uint32_t *data);
int write_result(void);
void lamp(bool ready);
void reply_pin(bool on);
unsigned now_ms(void);
unsigned idle_total(void);
