#include "systick.h"

/*
 * 用 SysTick 实现精确延时（野火/正点原子经典写法）
 * 时钟源选 HCLK/8 = 9MHz（系统 72MHz 时），1 tick ≈ 0.111us
 * 每次调用自行设置 LOAD 并轮询 COUNTFLAG，不依赖 SysTick 中断。
 */
static uint8_t  fac_us = 0;   // 1us 需要的 tick 数（72MHz -> 9）

void SysTick_Init(void) {
  SysTick_CLKSourceConfig(SysTick_CLKSource_HCLK_Div8);
  fac_us = SystemCoreClock / 8000000;   // 72MHz -> 9
}

void delay_us(uint32_t us) {
  uint32_t ticks = us * fac_us;
  if (ticks == 0) return;

  SysTick->LOAD = ticks - 1;            // 装载计数值
  SysTick->VAL  = 0;                    // 清空当前值
  SysTick->CTRL |= SysTick_CTRL_ENABLE_Msk;              // 使能
  while ((SysTick->CTRL & (1 << 16)) == 0);              // 等 COUNTFLAG 置位
  SysTick->CTRL &= ~SysTick_CTRL_ENABLE_Msk;             // 关闭
  SysTick->VAL  = 0;
}

void delay_ms(uint32_t ms) {
  while (ms--) delay_us(1000);
}
