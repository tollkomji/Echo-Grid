#include "bench.h"
#include "main.h"
#include "selection.h"
#include <stdio.h>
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
    I2C1->CR2=0xd0u|I2C_CR2_START|I2C_CR2_AUTOEND|((write ? 2u : 1u)<<16);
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
        I2C1->CR2=0xd0u|I2C_CR2_START|I2C_CR2_AUTOEND|I2C_CR2_RD_WRN|((uint32_t)n<<16);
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

static Result ping(uint32_t *pulse, uint16_t *mm)
{
    trigger();
    uint32_t sent = micros();
    while (!HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_9))
        if (micros()-sent >= 30000) return TIMEOUT;
    uint32_t edge = micros();
    while (HAL_GPIO_ReadPin(GPIOA, GPIO_PIN_9))
        if (micros()-sent >= 30000) return TIMEOUT;
    *pulse = micros()-edge;
    return distance(*pulse,mm);
}

void bench(void)
{
    uint8_t id = 0;
    uint16_t x=0,y=0,mm=0;
    uint32_t pulse=0;
    Selection s = {0};
    Motion m = {0};
    HAL_Delay(80);
    unsigned bad = HAL_I2C_IsDeviceReady(&hi2c1, 0x69u<<1, 1, 5);
    printf("PROBE69=%u\r\n",bad);
    HAL_I2C_DeInit(&hi2c1);
    HAL_I2C_Init(&hi2c1);
    Result boot = wake(imu_io,&id);
    printf("ID=%02x WAKE=%u\r\n",id,boot);
    uint32_t next = HAL_GetTick();
    for (unsigned i=0;;i++) {
        if (i && (int32_t)(HAL_GetTick()-next)<0) {
            do { __NOP(); } while ((int32_t)(HAL_GetTick()-next)<0);
        }
        next += 20;
        Result a = joystick(&x,&y);
        if (boot != OK && i%10 == 0) boot = wake(imu_io,&id);
        Result b = boot == OK ? sample(imu_io,&m) : boot;
        if (b != OK) boot = b;
        select_cell(&s,a,x,y,b,&m);
        if (i%5 == 0) {
            pulse=0; mm=0;
            Result e = ping(&pulse,&mm);
            HAL_GPIO_WritePin(GPIOA, GPIO_PIN_5, s.ready ? GPIO_PIN_SET : GPIO_PIN_RESET);
            printf("%s t=%lu adc=%u x=%u y=%u imu=%u a=%d,%d,%d g=%d,%d,%d echo=%u us=%lu mm=%u cell=%u ready=%u\r\n",
                i?"LIVE":"SELF",HAL_GetTick(),a,x,y,b,m.a[0],m.a[1],m.a[2],m.g[0],m.g[1],m.g[2],e,pulse,mm,s.cell,s.ready);
        }
    }
}
