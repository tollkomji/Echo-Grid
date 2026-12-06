#pragma once
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"

extern TaskHandle_t console;
extern volatile unsigned ticks, tick_counts, switches, tick_peak;
extern unsigned irq_worst, switch_worst;
void clock_tick(void);
void echo_irq(void);
void os_trace(void);
void diagnostic(void);
void line(const char *,...);
void raw_line(const char *,...);
void report_tasks(void);
void measure_delay(unsigned *max, unsigned start);
