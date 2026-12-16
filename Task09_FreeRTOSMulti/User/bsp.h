/**
 ******************************************************************************
 * @file    bsp.h
 * @brief   板级硬件抽象层（STM32F10x 标准外设库）
 *          所有与具体电路相关的引脚定义集中在此处，换板只需修改本文件。
 ******************************************************************************
 */
#ifndef __BSP_H
#define __BSP_H

#include "stm32f10x.h"

/*=========================== 引脚配置（按实际电路修改） ===========================*/
/* LED：以“蓝板”BluePill 为例，PC13 为板载 LED，低电平点亮 */
#define LED_PORT                GPIOC
#define LED_CLK                 RCC_APB2Periph_GPIOC
#define LED0_PIN                GPIO_Pin_13
#define LED1_PIN                GPIO_Pin_14
#define LED2_PIN                GPIO_Pin_15
#define LED_ACTIVE_LOW          1

/* 蜂鸣器：PB8，高电平响 */
#define BEEP_PORT               GPIOB
#define BEEP_CLK                RCC_APB2Periph_GPIOB
#define BEEP_PIN                GPIO_Pin_8
#define BEEP_ACTIVE_LEVEL       1

/* 按键：PA0 / PA5 / PA6，按下为高电平 */
#define KEY_PORT                GPIOA
#define KEY_CLK                 RCC_APB2Periph_GPIOA
#define KEY0_PIN                GPIO_Pin_0
#define KEY1_PIN                GPIO_Pin_5
#define KEY2_PIN                GPIO_Pin_6
#define KEY_ACTIVE_LEVEL        1
#define KEY_COUNT               3

/* DHT11 单总线数据脚：PB12 */
#define DHT11_PORT              GPIOB
#define DHT11_CLK               RCC_APB2Periph_GPIOB
#define DHT11_PIN               GPIO_Pin_12

/* 调试串口：USART1，PA9-TX / PA10-RX，115200-8-N-1 */
#define DEBUG_USART             USART1
#define DEBUG_USART_CLK         RCC_APB2Periph_USART1
#define DEBUG_USART_TX_PORT     GPIOA
#define DEBUG_USART_RX_PORT     GPIOA
#define DEBUG_USART_GPIO_CLK    RCC_APB2Periph_GPIOA
#define DEBUG_USART_TX_PIN      GPIO_Pin_9
#define DEBUG_USART_RX_PIN      GPIO_Pin_10
#define DEBUG_USART_BAUDRATE    115200

/*=========================== 对外接口 ===========================*/
void     BSP_Init(void);

void     BSP_LED_On(uint8_t led);       /* led: 0~2 */
void     BSP_LED_Off(uint8_t led);
void     BSP_LED_Toggle(uint8_t led);

void     BSP_Beep_On(void);
void     BSP_Beep_Off(void);
void     BSP_Beep_Toggle(void);

uint8_t  BSP_Key_Read(uint8_t key);     /* key: 0~2，返回 1 表示按下 */

void     BSP_USART_SendChar(uint8_t ch);
void     BSP_USART_SendString(const char *str);

/* DHT11 单总线底层操作 */
void     BSP_DHT11_IO_Out(void);
void     BSP_DHT11_IO_In(void);
void     BSP_DHT11_Write(uint8_t level);
uint8_t  BSP_DHT11_Read(void);

/* 基于 Cortex-M3 DWT 周期计数器的精确微秒延时 */
void     BSP_Delay_us_Init(void);
void     BSP_Delay_us(uint32_t us);

#endif /* __BSP_H */
