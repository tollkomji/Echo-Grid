#include "main.h"
#include "ao/app.h"
void trigger_level(bool on) {GPIOA->BSRR=on?GPIO_PIN_8:GPIO_PIN_8<<16;}
unsigned timer(void){return TIM3->CNT;}
void echo_irq(void) {
    static uint16_t rise;
    BaseType_t wake=pdFALSE;
    if (__HAL_GPIO_EXTI_GET_RISING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_RISING_IT(GPIO_PIN_9);
        rise=timer();
    }
    if (__HAL_GPIO_EXTI_GET_FALLING_IT(GPIO_PIN_9)) {
        __HAL_GPIO_EXTI_CLEAR_FALLING_IT(GPIO_PIN_9);
        unsigned at=timer();
        Incoming *p=Q_NEW_FROM_ISR(Incoming,EDGE);
        p->at=at;p->width=(uint16_t)(at-rise);
        QACTIVE_POST_FROM_ISR(control,&p->super,&wake,0);
    }
    portYIELD_FROM_ISR(wake);
}
