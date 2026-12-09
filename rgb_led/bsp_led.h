#ifndef __BSP_LED_H
#define __BSP_LED_H

#include "stm32f10x.h"

/*
 * 野火 STM32F103 开发板（霸道 / 指南者等）板载 RGB 三色灯
 *   红灯 -> PB0
 *   绿灯 -> PB1
 *   蓝灯 -> PB5
 *
 * 野火板子常用接法：LED 正极接 3.3V（共阳极），负极接 GPIO，
 * 因此【低电平点亮、高电平熄灭】。
 * 如果你的板子实际是共阴极（负极接地），把下面 LED_ON / LED_OFF 对调即可：
 *   #define LED_ON   1
 *   #define LED_OFF  0
 */
#define LED_ON    0
#define LED_OFF   1

#define LED_R_GPIO_PORT   GPIOB
#define LED_R_GPIO_PIN    GPIO_Pin_0
#define LED_G_GPIO_PORT   GPIOB
#define LED_G_GPIO_PIN    GPIO_Pin_1
#define LED_B_GPIO_PORT   GPIOB
#define LED_B_GPIO_PIN    GPIO_Pin_5
#define LED_GPIO_CLK      RCC_APB2Periph_GPIOB
#define LED_GPIO_PORT     GPIOB

#define LED_WRITE(port, pin, level)  GPIO_WriteBit((port), (pin), (BitAction)(level))

void LED_GPIO_Config(void);
/* r/g/b 参数：1 = 点亮，0 = 熄灭 */
void LED_RGB(uint8_t r, uint8_t g, uint8_t b);

#endif /* __BSP_LED_H */
