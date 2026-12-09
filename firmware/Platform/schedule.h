#pragma once
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "queue.h"

extern volatile unsigned ticks, tick_counts, switches, tick_peak;
extern unsigned irq_worst, switch_worst;
void clock_tick(void);
void echo_irq(void);
void diagnostic(void);
void raw_line(const char *,...);
void measure_delay(unsigned *max, unsigned start);
