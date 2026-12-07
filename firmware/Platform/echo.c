#include "main.h"
#include "bench.h"
#include "schedule.h"
static volatile unsigned rise,width,armed;
void echo_irq(void) {
    if (__HAL_GPIO_EXTI_GET_RISING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_RISING_IT(GPIO_PIN_9);
        if (armed==1) { rise=TIM3->CNT; armed=2; }
    }
    if (__HAL_GPIO_EXTI_GET_FALLING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_FALLING_IT(GPIO_PIN_9);
        if (armed==2) {
            width=(uint16_t)(TIM3->CNT-rise);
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
    unsigned start=TIM3->CNT;
    trigger();
    unsigned notified=ulTaskNotifyTakeIndexed(2,pdTRUE,pdMS_TO_TICKS(30));
    armed=0;
    if (!notified || (uint16_t)(rise-start)+width>30000) return TIMEOUT;
    *pulse=width;
    return distance(width,mm);
}
