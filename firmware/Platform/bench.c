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

Result imu_io(bool write, uint8_t reg, uint8_t *buf, uint8_t n)
{
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_SET);
    HAL_StatusTypeDef status = write ?
        HAL_I2C_Mem_Write(&hi2c1, 0xd0, reg, 1, buf, n, 5) :
        HAL_I2C_Mem_Read(&hi2c1, 0xd0, reg, 1, buf, n, 5);
    HAL_GPIO_WritePin(GPIOB, GPIO_PIN_5, GPIO_PIN_RESET);
    if (status == HAL_OK) return OK;
    if (hi2c1.ErrorCode & HAL_I2C_ERROR_AF) return NACK;
    return status == HAL_TIMEOUT || (hi2c1.ErrorCode & HAL_I2C_ERROR_TIMEOUT) ? TIMEOUT : IO_ERROR;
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
    unsigned bad = HAL_I2C_IsDeviceReady(&hi2c1, 0x69u<<1, 1, 5);
    Result boot = wake(imu_io,&id);
    printf("PROBE69=%u ID=%02x WAKE=%u\r\n",bad,id,boot);
    uint32_t next = HAL_GetTick();
    for (unsigned i=0;;i++) {
        if (i && (int32_t)(HAL_GetTick()-next)<0) {
            do { __WFI(); } while ((int32_t)(HAL_GetTick()-next)<0);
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
