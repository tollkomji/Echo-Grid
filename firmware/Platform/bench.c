#include "bench.h"
#include "main.h"
#include "selection.h"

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

#include "ao/app.h"
void pin(unsigned n,bool high) {
    GPIOB->BSRR=1u<<(n+(high?0:16));
}
void adc_start(unsigned ch) {
    ADC1->ISR=ADC_ISR_EOC|ADC_ISR_EOS|ADC_ISR_OVR;
    ADC1->CHSELR=(ADC1->CFGR1&ADC_CFGR1_CHSELRMOD)?(0xfffffff0u|ch):(1u<<ch);
    ADC1->CR|=ADC_CR_ADSTART;
}
int adc_value(void) {
    return ADC1->ISR&ADC_ISR_EOC?(int)ADC1->DR:-1;
}
void reg_start(bool off,bool wr) {
    I2C1->ICR=I2C_ICR_STOPCF|I2C_ICR_NACKCF|I2C_ICR_BERRCF|I2C_ICR_ARLOCF;
    I2C1->CR2=(off?0xd2u:0xd0u)|I2C_CR2_START|I2C_CR2_AUTOEND|((wr?2u:1u)<<16);
}
void read_start(unsigned n) {
    I2C1->ICR=I2C_ICR_STOPCF;
    if(n==14)I2C1->CR1|=I2C_CR1_RXIE;
    I2C1->CR2=0xd0|I2C_CR2_START|I2C_CR2_AUTOEND|I2C_CR2_RD_WRN|(n<<16);
}
// -2 fault, -1 no progress, otherwise data or completion
int reg_step(unsigned phase,unsigned byte) {
    unsigned s=I2C1->ISR;
    if(s&(I2C_ISR_NACKF|I2C_ISR_BERR|I2C_ISR_ARLO))return -2;
    if(phase==0 && (s&I2C_ISR_TXIS)){I2C1->TXDR=byte;return 0;}
    if(phase==1 && (s&I2C_ISR_STOPF))return 0;
    if(phase==2 && (s&I2C_ISR_RXNE))return I2C1->RXDR;
    return -1;
}
void reset_bus(void) {
    I2C1->CR1&=~I2C_CR1_RXIE;
    __HAL_I2C_DISABLE(&hi2c1);
    __HAL_I2C_ENABLE(&hi2c1);
    NVIC_SetPendingIRQ(I2C1_IRQn);
}
#define AREA 0x08007000u
static const Store journal={.base=(const uint8_t *)AREA};
int load_grid(Grid *out) { return restore(&journal,out); }
unsigned erases,erase_rc,word;
bool start_write(unsigned off,const uint32_t *data) {
    if(HAL_FLASH_Unlock()!=HAL_OK)return false;
    FLASH->SR=FLASH_FLAG_ALL_ERRORS|FLASH_SR_EOP;
    if(!data){
        erases++;
        MODIFY_REG(FLASH->CR,FLASH_CR_PNB,FLASH_CR_PER|((14+off/2048)<<FLASH_CR_PNB_Pos));
        FLASH->CR|=FLASH_CR_STRT;
    }else{
        FLASH->CR|=FLASH_CR_PG;
        volatile uint32_t *dst=(volatile uint32_t *)(AREA+off);
        dst[0]=data[0]; __ISB(); dst[1]=data[1];
    }
    return true;
}
int write_result(void) {
    if(FLASH->SR&(FLASH_SR_BSY1|FLASH_SR_CFGBSY))return -1;
    int ok=!(FLASH->SR&FLASH_FLAG_ALL_ERRORS);
    CLEAR_BIT(FLASH->CR,FLASH_CR_PER|FLASH_CR_PNB|FLASH_CR_PG);
    HAL_FLASH_Lock();
    return ok;
}
void lamp(bool ready){GPIOA->BSRR=ready?GPIO_PIN_5:GPIO_PIN_5<<16;}
void reply_pin(bool on){GPIOA->BSRR=on?GPIO_PIN_7:GPIO_PIN_7<<16;}
unsigned now_ms(void){return HAL_GetTick();}
void I2C1_IRQHandler(void){
    static uint8_t data[14],i;
    BaseType_t woken=pdFALSE;
    if(!(I2C1->CR1&I2C_CR1_RXIE)){
        i=0;(void)I2C1->RXDR;
    }else if(I2C1->ISR&I2C_ISR_RXNE){
        data[i++]=I2C1->RXDR;
        if(i==14){
            I2C1->CR1&=~I2C_CR1_RXIE;
            Msg *p=Q_NEW_FROM_ISR(Msg,BURST);
            for(unsigned j=0;j<14;j++)p->bytes[j]=data[j];
            i=0;QACTIVE_POST_FROM_ISR(inputs,&p->super,&woken,0);
        }
    }
    portYIELD_FROM_ISR(woken);
}
