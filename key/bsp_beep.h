#ifndef __BSP_BEEP_H
#define __BSP_BEEP_H

#include "stm32f10x.h"

/*
 * 野火「指南者」蜂鸣器
 * 原理图依据：野火_指南者原理图_2020-05-06.pdf 第 3 页
 *   PA8(BEEP) -> R19(1K) -> R8(2.7K) -> Q4(NPN, S8050) -> BEEP1 -> 3V3
 * PA8 输出高电平时三极管导通，蜂鸣器响；低电平静音。
 */
#define BEEP_PORT     GPIOA
#define BEEP_PIN      GPIO_Pin_8
#define BEEP_CLK      RCC_APB2Periph_GPIOA

#define BEEP_ON()     GPIO_SetBits(BEEP_PORT, BEEP_PIN)
#define BEEP_OFF()    GPIO_ResetBits(BEEP_PORT, BEEP_PIN)

void BEEP_GPIO_Config(void);

#endif /* __BSP_BEEP_H */
