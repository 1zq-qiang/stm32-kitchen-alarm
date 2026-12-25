#include "stm32f10x_min.h"
#include <stdio.h>
#include <string.h>

/* ---------------- 用户可调整参数 ---------------- */
#define RELAY_ACTIVE_LOW       1
#define FLAME_ACTIVE_LOW       1
#define RAIN_ACTIVE_LOW        1
#define GAS_ALARM_THRESHOLD    1800u   /* PA2 通用气敏模块 AO 原始 ADC 阈值 */
#define MQ2_ALARM_THRESHOLD    1800u   /* PA0 MQ2 AO 原始 ADC 阈值 */
#define DHT11_ENABLE           1
#define OLED_ENABLE            1
#define WIFI_ENABLE            1
/* ------------------------------------------------ */

#define OLED_ADDR 0x3C
#define WIFI_SSID "KitchenAlarm"
#define WIFI_PASS "12345678"

volatile uint32_t g_ms = 0;
static uint16_t adc_mq2 = 0, adc_gas = 0;
static int temperature = 0, humidity = 0;
static uint8_t dht_ok = 0;
static uint8_t flame_alarm = 0, gas_alarm = 0, smoke_alarm = 0;
static uint8_t rain_detected = 0;

void SysTick_Handler(void) { g_ms++; }
static void delay_ms(uint32_t ms) { uint32_t t=g_ms; while((g_ms-t)<ms){} }
static void delay_us(volatile uint32_t us) { while(us--) { volatile int i; for(i=0;i<7;i++){} } }

static void gpio_init(void) {
    RCC->APB2ENR |= (1u<<2) | (1u<<3) | (1u<<0); /* GPIOA GPIOB AFIO */
    /* PA0, PA2 analog; PA1 input pull-up; PA8 output OD for DHT; PA9 UART TX AF PP; PA10 input */
    GPIOA->CRL &= ~((0xFu<<0)|(0xFu<<4)|(0xFu<<8));
    GPIOA->CRL |=  (0x0u<<0) | (0x8u<<4) | (0x0u<<8);
    GPIOA->ODR |= (1u<<1);
    GPIOA->CRH &= ~((0xFu<<0)|(0xFu<<4)|(0xFu<<8));
    GPIOA->CRH |=  (0x6u<<4) | (0x4u<<8); /* PA9 AF PP 2MHz; PA10 floating input */
    /* PA8 open-drain output 2MHz */
    GPIOA->CRH = (GPIOA->CRH & ~(0xFu<<0)) | (0x6u<<0);
    GPIOA->ODR |= (1u<<8);

    /* PB0/PB1 relay outputs; PB6/PB7 I2C open drain; PB11 input pull-up */
    GPIOB->CRL &= ~((0xFu<<0)|(0xFu<<4)|(0xFu<<24)|(0xFu<<28));
    GPIOB->CRL |=  (0x2u<<0)|(0x2u<<4)|(0xFu<<24)|(0xFu<<28); /* PB6/PB7 AF open-drain I2C1 */
    GPIOB->CRH &= ~(0xFu<<12);
    GPIOB->CRH |=  (0x8u<<12);
    GPIOB->ODR |= (1u<<11);
#if RELAY_ACTIVE_LOW
    GPIOB->BSRR = (1u<<0)|(1u<<1); /* relay OFF */
#else
    GPIOB->BRR = (1u<<0)|(1u<<1);
#endif
}

static void relay_set(uint8_t r1, uint8_t r2) {
#if RELAY_ACTIVE_LOW
    if(r1) GPIOB->BRR=(1u<<0); else GPIOB->BSRR=(1u<<0);
    if(r2) GPIOB->BRR=(1u<<1); else GPIOB->BSRR=(1u<<1);
#else
    if(r1) GPIOB->BSRR=(1u<<0); else GPIOB->BRR=(1u<<0);
    if(r2) GPIOB->BSRR=(1u<<1); else GPIOB->BRR=(1u<<1);
#endif
}

static void adc_init(void) {
    RCC->APB2ENR |= (1u<<9) | (1u<<2); /* ADC1 + GPIOA */
    RCC->CFGR = (RCC->CFGR & ~(3u<<14)) | (2u<<14); /* ADC clock PCLK2/6 */
    ADC1->CR1 = 0; ADC1->CR2 = (1u<<0);
    ADC1->SMPR2 |= (7u<<0) | (7u<<6); /* long sample PA0, PA2 */
    delay_ms(2);
    ADC1->CR2 |= (1u<<3); while(ADC1->CR2&(1u<<3)){}
    ADC1->CR2 |= (1u<<2); while(ADC1->CR2&(1u<<2)){}
}
static uint16_t adc_read(uint8_t ch) {
    ADC1->SQR1 = 0; ADC1->SQR3 = ch;
    ADC1->CR2 |= (1u<<22);
    while(!(ADC1->SR&(1u<<1))){}
    return (uint16_t)ADC1->DR;
}

static void usart1_init(void) {
    RCC->APB2ENR |= (1u<<14);
    USART1->BRR = 0x0045; /* 8MHz / 115200 */
    USART1->CR1 = (1u<<13)|(1u<<3)|(1u<<2);
}
static void uart_putc(char c) { while(!(USART1->SR&(1u<<7))){} USART1->DR=(uint16_t)c; }
static void uart_send(const char *s) { while(*s) uart_putc(*s++); }
/*static int uart_getc_timeout(char *c, uint32_t timeout) {
    uint32_t t=g_ms;
    while((g_ms-t)<timeout) { if(USART1->SR&(1u<<5)){*c=(char)USART1->DR; return 1;} }
    return 0;
}*/
static void esp_init(void) {
#if WIFI_ENABLE
    char c;
    delay_ms(1500);
    uart_send("AT\r\n"); delay_ms(500);
    while(USART1->SR&(1u<<5)) (void)USART1->DR;
    uart_send("ATE0\r\n"); delay_ms(300);
    uart_send("AT+CWMODE=2\r\n"); delay_ms(500);
    uart_send("AT+CWSAP=\""); uart_send(WIFI_SSID); uart_send("\",\"");
    uart_send(WIFI_PASS); uart_send("\",5,3\r\n"); delay_ms(800);
    uart_send("AT+CIPMUX=1\r\n"); delay_ms(300);
    uart_send("AT+CIPSERVER=1,80\r\n"); delay_ms(500);
    (void)c;
#endif
}

/* SSD1306 using hardware I2C1 on PB6/PB7 */
static void i2c_init(void) {
    RCC->APB1ENR |= (1u<<21);      /* I2C1 clock */
    I2C1->CR1 = (1u<<15);          /* software reset */
    I2C1->CR1 = 0;
    I2C1->CR2 = 8;                 /* PCLK1 = 8MHz */
    I2C1->CCR = 40;                /* 100kHz standard mode */
    I2C1->TRISE = 9;
    I2C1->CR1 = 1;                 /* peripheral enable */
}
static void i2c_wait(volatile uint32_t mask) {
    uint32_t t=1000000u;
    while(!(I2C1->SR1 & mask) && --t) {}
}
static void i2c_start(void) {
    I2C1->CR1 |= (1u<<8);
    i2c_wait(1u<<0);               /* SB */
}
static void i2c_addr(void) {
    I2C1->DR = (uint8_t)(OLED_ADDR<<1);
    i2c_wait(1u<<1);               /* ADDR */
    (void)I2C1->SR1; (void)I2C1->SR2;
}
static void i2c_write(uint8_t d) {
    I2C1->DR = d;
    i2c_wait(1u<<7);               /* TXE */
}
static void i2c_stop(void) {
    i2c_wait(1u<<2);               /* BTF */
    I2C1->CR1 |= (1u<<9);
}
static void oled_cmd(uint8_t c){
    i2c_start(); i2c_addr(); i2c_write(0x00); i2c_write(c); i2c_stop();
}
static void oled_data(uint8_t d){
    i2c_start(); i2c_addr(); i2c_write(0x40); i2c_write(d); i2c_stop();
}
static const uint8_t font5x7[96][5] = {
#include "font5x7.inc"
};
static void oled_init(void){
#if OLED_ENABLE
    i2c_init();
    delay_ms(100);
    oled_cmd(0xAE); oled_cmd(0x20); oled_cmd(0x00); oled_cmd(0x40);
    oled_cmd(0xA1); oled_cmd(0xC8); oled_cmd(0x81); oled_cmd(0x7F);
    oled_cmd(0xA6); oled_cmd(0xA8); oled_cmd(0x3F); oled_cmd(0xD3);
    oled_cmd(0x00); oled_cmd(0xD5); oled_cmd(0x80); oled_cmd(0xD9);
    oled_cmd(0xF1); oled_cmd(0xDA); oled_cmd(0x12); oled_cmd(0xDB);
    oled_cmd(0x40); oled_cmd(0x8D); oled_cmd(0x14); oled_cmd(0xAF);
#endif
}
static void oled_pos(uint8_t x,uint8_t page){ oled_cmd(0xB0|page); oled_cmd(0x00|(x&0x0F)); oled_cmd(0x10|(x>>4)); }
static void oled_text(uint8_t x,uint8_t page,const char *s){
#if OLED_ENABLE
    oled_pos(x,page);
    while(*s){ unsigned char ch=(unsigned char)*s++; if(ch<32||ch>127) ch='?';
        for(int i=0;i<5;i++) oled_data(font5x7[ch-32][i]); oled_data(0);
    }
#endif
}
static void oled_clear(void){ for(int p=0;p<8;p++){oled_pos(0,p);for(int i=0;i<128;i++)oled_data(0);} }

static uint8_t dht_read(void) {
#if DHT11_ENABLE
    uint8_t data[5]={0}, i, j;
    GPIOA->BRR=(1u<<8); delay_ms(20);
    GPIOA->BSRR=(1u<<8); delay_us(30);
    /* switch PA8 to floating input */
    GPIOA->CRH=(GPIOA->CRH&~(0xFu<<0))|(0x4u<<0);
    uint32_t timeout=0;
    while(GPIOA->IDR&(1u<<8)){if(++timeout>10000)goto fail;}
    timeout=0; while(!(GPIOA->IDR&(1u<<8))){if(++timeout>10000)goto fail;}
    timeout=0; while(GPIOA->IDR&(1u<<8)){if(++timeout>10000)goto fail;}
    for(i=0;i<5;i++) for(j=0;j<8;j++){
        timeout=0; while(!(GPIOA->IDR&(1u<<8))){if(++timeout>10000)goto fail;}
        delay_us(35); data[i]<<=1; if(GPIOA->IDR&(1u<<8)) data[i]|=1;
        timeout=0; while(GPIOA->IDR&(1u<<8)){if(++timeout>10000)goto fail;}
    }
    GPIOA->CRH=(GPIOA->CRH&~(0xFu<<0))|(0x6u<<0); GPIOA->BSRR=(1u<<8);
    if((uint8_t)(data[0]+data[1]+data[2]+data[3])!=data[4]) return 0;
    humidity=data[0]; temperature=data[2]; return 1;
fail:
    GPIOA->CRH=(GPIOA->CRH&~(0xFu<<0))|(0x6u<<0); GPIOA->BSRR=(1u<<8);
    return 0;
#else
    return 0;
#endif
}

static void sensors_read(void){
    adc_mq2=adc_read(0); adc_gas=adc_read(2);
#if FLAME_ACTIVE_LOW
    flame_alarm=((GPIOB->IDR&(1u<<11))==0);
#else
    flame_alarm=((GPIOB->IDR&(1u<<11))!=0);
#endif
#if RAIN_ACTIVE_LOW
    rain_detected=((GPIOA->IDR&(1u<<1))==0);
#else
    rain_detected=((GPIOA->IDR&(1u<<1))!=0);
#endif
    smoke_alarm=(adc_mq2>MQ2_ALARM_THRESHOLD);
    gas_alarm=(adc_gas>GAS_ALARM_THRESHOLD);
    dht_ok=dht_read();
}

static void display_update(void){
    char line[24];
    oled_clear();
    snprintf(line,sizeof(line),"Kitchen Alarm"); oled_text(0,0,line);
    snprintf(line,sizeof(line),"T:%dC H:%d%%",temperature,humidity); oled_text(0,2,line);
    snprintf(line,sizeof(line),"MQ2:%u GAS:%u",adc_mq2,adc_gas); oled_text(0,4,line);
    snprintf(line,sizeof(line),"F:%d R:%d DHT:%d",flame_alarm,rain_detected,dht_ok); oled_text(0,6,line);
}

static void wifi_poll(void){
#if WIFI_ENABLE
    char c; static char buf[160]; static uint16_t n=0; static int link=0;
    while(USART1->SR&(1u<<5)){
        c=(char)USART1->DR;
        if(c=='+') { buf[0]=c; n=1; }
        else if(n<sizeof(buf)-1) buf[n++]=c;
        if(c=='\n' && n>0){
            buf[n]=0;
            char *p=strstr(buf,"+IPD,");
            if(p){ link=1; }
            if(link && (strstr(buf,"GET / ") || strstr(buf,"GET /HTTP"))){
                char body[600], head[180]; int bl;
                snprintf(body,sizeof(body),
                    "<html><meta name='viewport' content='width=device-width'><h2>Kitchen Alarm</h2>"
                    "<p>MQ2 ADC: %u</p><p>Gas sensor ADC: %u</p><p>Temp: %d C</p><p>Humidity: %d %%</p>"
                    "<p>Flame alarm: %s</p><p>Smoke alarm: %s</p><p>Gas alarm: %s</p><p>Rain: %s</p></html>",
                    adc_mq2,adc_gas,temperature,humidity,flame_alarm?"YES":"NO",
                    smoke_alarm?"YES":"NO",gas_alarm?"YES":"NO",rain_detected?"YES":"NO");
                bl=(int)strlen(body);
                snprintf(head,sizeof(head),"HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nConnection: close\r\nContent-Length: %d\r\n\r\n",bl);
                char cmd[40]; snprintf(cmd,sizeof(cmd),"AT+CIPSEND=0,%d\r\n",(int)(strlen(head)+bl));
                uart_send(cmd); delay_ms(150);
                uart_send(head); uart_send(body); delay_ms(100);
                uart_send("AT+CIPCLOSE=0\r\n");
            }
            n=0; link=0;
        }
    }
#endif
}

int main(void){
    SystemInit();
    SysTick_Config(8000); /* HSI 8MHz -> 1ms */
    gpio_init(); adc_init(); usart1_init();
    oled_init(); oled_clear();
    oled_text(0,0,"Kitchen Alarm");
    oled_text(0,2,"Starting...");
    esp_init();
    delay_ms(1500);
    while(1){
        sensors_read();
        /* Relay1: alarm output; Relay2: ventilation output for gas/smoke.
           Do not connect safety-critical equipment before bench testing. */
        relay_set((flame_alarm||gas_alarm||smoke_alarm), (gas_alarm||smoke_alarm));
        display_update();
        wifi_poll();
        delay_ms(800);
    }
}
