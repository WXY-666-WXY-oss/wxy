#ifndef __SYSTICK_H
#define __SYSTICK_H

#include "stm32f10x.h"

void SysTick_Init(void);   // 初始化 SysTick 时基
void delay_us(uint32_t us);
void delay_ms(uint32_t ms);

#endif
