#ifndef __DHT11_H
#define __DHT11_H

#include "stm32f10x.h"

/* ======== 数据脚：PE6（按你的实际接线设置）========
   接线：模块 VCC->3.3V(或5V)，GND->GND，DATA->PE6。
         DATA 与 VCC 之间建议加 4.7kΩ 上拉电阻。
   若换脚，只改下面 3 个宏：PORT / RCC / PIN。            */
#define DHT11_PORT            GPIOE
#define DHT11_RCC             RCC_APB2Periph_GPIOE
#define DHT11_PIN             GPIO_Pin_6

typedef struct {
  uint8_t  hum_int;      // 湿度整数
  uint8_t  hum_dec;      // 湿度小数
  uint8_t  temp_int;     // 温度整数（绝对值）
  uint8_t  temp_dec;     // 温度小数（去掉符号位后的值）
  uint8_t  negative;     // 1 = 负温度
  float    humidity;     // 换算后的湿度 %RH
  float    temperature;  // 换算后的温度 ℃
} DHT11_Data;

void DHT11_Init(void);
uint8_t DHT11_Read(DHT11_Data *data);   // 返回 0=成功, 1=失败(校验错/超时/间隔不足)

#endif
