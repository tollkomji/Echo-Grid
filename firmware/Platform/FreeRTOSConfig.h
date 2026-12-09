#pragma once
#include <stdint.h>
#ifndef RATE
#define RATE 1000
#endif
#ifndef EXP
#define EXP 0
#endif
#define configCPU_CLOCK_HZ 48000000UL
#define configTICK_RATE_HZ RATE
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
#define configUSE_PREEMPTION 1
#define configUSE_TIME_SLICING 0
#define configENABLE_MPU 0
#define configUSE_IDLE_HOOK 0
#define configUSE_TICK_HOOK 1
#define configMAX_PRIORITIES 8
#define configMINIMAL_STACK_SIZE 128
#define configMAX_TASK_NAME_LEN 10
#define configSUPPORT_STATIC_ALLOCATION 1
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
#define configSUPPORT_DYNAMIC_ALLOCATION (EXP==6)
#define configTOTAL_HEAP_SIZE 256
#define configUSE_MALLOC_FAILED_HOOK (EXP==6)
#define configCHECK_FOR_STACK_OVERFLOW ((EXP==4)?0:2)
#define configUSE_MUTEXES 1
#define configUSE_RECURSIVE_MUTEXES 1
#define configUSE_TASK_NOTIFICATIONS 1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 3
#define configUSE_TRACE_FACILITY 1
#define configGENERATE_RUN_TIME_STATS 1
#define configUSE_TIMERS 0
#define configTIMER_TASK_STACK_DEPTH 128
#define INCLUDE_xTaskGetIdleTaskHandle 1
#define INCLUDE_uxTaskGetStackHighWaterMark 1
#define INCLUDE_vTaskDelay 1
#define INCLUDE_xTaskDelayUntil 1
#define INCLUDE_vTaskSuspend 1
#define INCLUDE_xTaskGetCurrentTaskHandle 1
#define INCLUDE_eTaskGetState 1
void os_fault(unsigned n);
uint32_t micros(void);
void switch_begin(void);
#define traceTASK_SWITCHED_OUT() switch_begin()
void switched(void *t);
#define traceTASK_SWITCHED_IN() switched(pxCurrentTCB)
#define configASSERT(x) do { if (!(x)) os_fault(__LINE__); } while(0)
#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() ((void)0)
#define portGET_RUN_TIME_COUNTER_VALUE() micros()
void queue_peak(const void *q,unsigned used);
#define traceQUEUE_RECEIVE(q) queue_peak(q,(q)->uxMessagesWaiting)
