#include "bench.h"
#include "main.h"
#include "selection.h"
#include <stdio.h>
bool fault;
extern ADC_HandleTypeDef axes;
extern I2C_HandleTypeDef hi2c1;

uint32_t micros(void)
{
    uint32_t a, down;
    do {
        a = HAL_GetTick();
        down = SysTick->VAL;
    } while (a != HAL_GetTick());
    return 1000u*a + (SysTick->LOAD - down)/48;
}

static Result wait_i2c(uint32_t flag, uint32_t start)
{
    for (;;) {
        uint32_t status=I2C1->ISR;
        if (status & I2C_ISR_NACKF) return NACK;
        if (status & (I2C_ISR_BERR|I2C_ISR_ARLO)) return IO_ERROR;
        if (status & flag) return OK;
        if (HAL_GetTick()-start >= 5) return TIMEOUT;
    }
}

Result imu_io(bool write, uint8_t reg, uint8_t *buf, uint8_t n)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);
    uint32_t start=HAL_GetTick();
    I2C1->ICR=I2C_ICR_STOPCF|I2C_ICR_NACKCF|I2C_ICR_BERRCF|I2C_ICR_ARLOCF;
    I2C1->CR2=(fault ? 0xd2u : 0xd0u)|I2C_CR2_START|I2C_CR2_AUTOEND|((write ? 2u : 1u)<<16);
    Result r=wait_i2c(I2C_ISR_TXIS,start);
    if (r==OK) I2C1->TXDR=reg;
    if (write && r==OK) {
        // TXIS may still belong to the register byte immediately after TXDR.
        uint32_t sent=micros();
        while (micros()-sent < 230) {}
        r=wait_i2c(I2C_ISR_TXIS,start);
        if (r==OK) I2C1->TXDR=buf[0];
    }
    if (r==OK) r=wait_i2c(I2C_ISR_STOPF,start);
    // Leave the bus free after a completed STOP before starting the next address.
    uint32_t idle = micros();
    while (micros()-idle < 35) {}
    if (r==OK && !write) {
        I2C1->ICR=I2C_ICR_STOPCF;
        I2C1->CR2=(fault ? 0xd2u : 0xd0u)|I2C_CR2_START|I2C_CR2_AUTOEND|I2C_CR2_RD_WRN|((uint32_t)n<<16);
        for (uint8_t i=0; i<n && r==OK; ++i) {
            r=wait_i2c(I2C_ISR_RXNE,start);
            if (r==OK) buf[i]=I2C1->RXDR;
        }
        if (r==OK) r=wait_i2c(I2C_ISR_STOPF,start);
    }
    idle = micros();
    while (micros()-idle < 35) {}
    if (r!=OK) {
        __HAL_I2C_DISABLE(&hi2c1);
        __HAL_I2C_ENABLE(&hi2c1);
    }
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);
    return r;
}

static Result convert(uint32_t input, uint16_t *out)
{
    ADC_ChannelConfTypeDef channel = {.Channel=input, .Rank=ADC_REGULAR_RANK_1,
        .SamplingTime=ADC_SAMPLINGTIME_COMMON_1};
    if (HAL_ADC_ConfigChannel(&axes, &channel) != HAL_OK ||
        HAL_ADC_Start(&axes) != HAL_OK) return IO_ERROR;
    HAL_StatusTypeDef r = HAL_ADC_PollForConversion(&axes, 2);
    if (r == HAL_OK) *out = HAL_ADC_GetValue(&axes);
    if (HAL_ADC_Stop(&axes) != HAL_OK) return IO_ERROR;
    return r == HAL_OK ? OK : TIMEOUT;
}

Result joystick(uint16_t *x, uint16_t *y)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_SET);
    Result r = convert(ADC_CHANNEL_0, x);
    if (r == OK) r = convert(ADC_CHANNEL_1, y);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_4, GPIO_PIN_RESET);
    return r;
}

void trigger(void)
{
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_SET);
    uint32_t a = micros();
    while (micros() - a < 12) {}
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_8, GPIO_PIN_RESET);
}

Result ping(uint32_t *pulse, uint16_t *mm)
{
    trigger();
    uint32_t sent = micros();
    while (!(GPIOA->IDR & GPIO_PIN_9))
        if (micros()-sent >= 30000) return TIMEOUT;
    uint32_t edge = micros();
    while (GPIOA->IDR & GPIO_PIN_9)
        if (micros()-sent >= 30000) return TIMEOUT;
    *pulse = micros()-edge;
    return distance(*pulse,mm);
}
