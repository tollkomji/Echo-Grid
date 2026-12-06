#include "main.h"
#include "bench.h"
#include "schedule.h"
static volatile unsigned rise,width,armed;
static unsigned edge_time(void) {
    // EXTI can preempt the pending millisecond tick just after reload.
    unsigned tick=HAL_GetTick();
    unsigned down=SysTick->VAL;
    if ((SCB->ICSR & SCB_ICSR_PENDSTSET_Msk) && down>24000) tick++;
    return tick*1000+(SysTick->LOAD-down)/48;
}
void echo_irq(void) {
    if (__HAL_GPIO_EXTI_GET_RISING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_RISING_IT(GPIO_PIN_9);
        if (armed) rise=edge_time();
    }
    if (__HAL_GPIO_EXTI_GET_FALLING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_FALLING_IT(GPIO_PIN_9);
        if (armed && rise) {
            width=edge_time()-rise;
            armed=0;
            BaseType_t switch_now=pdFALSE;
            vTaskNotifyGiveIndexedFromISR(console,2,&switch_now);
            portYIELD_FROM_ISR(switch_now);
        }
    }
}
Result ping(uint32_t *pulse,uint16_t *mm) {
    ulTaskNotifyTakeIndexed(2,pdTRUE,0);
    rise=width=0;
    armed=1;
    trigger();
    unsigned start=micros();
    unsigned notified=ulTaskNotifyTakeIndexed(2,pdTRUE,pdMS_TO_TICKS(30));
    armed=0;
    if (!notified || (rise-start)+width>30000) return TIMEOUT;
    *pulse=width;
    return distance(width,mm);
}
