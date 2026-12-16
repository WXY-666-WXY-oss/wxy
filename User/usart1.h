#ifndef __USART1_H
#define __USART1_H

#include "stm32f10x.h"
#include <stdio.h>

void USART1_Init(uint32_t baud);   // PA9=TX, PA10=RX

#endif
