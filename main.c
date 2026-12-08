/******************************************************************************
  * @file     main.c
  * @brief    蜂鸣器「两短一长」提示音（最终版）
  * @note     节奏：短响 100ms → 停 150ms → 短响 100ms → 停 150ms
  *                 → 长响 300ms → 停 1500ms，无限循环
  *           引脚：同时驱动 PA8(指南者) 和 PC0(霸道)，兼容两种野火板
  *           驱动：响的期间输出方波，兼容有源/无源蜂鸣器
  ******************************************************************************/
#include "stm32f10x.h"
#include "bsp_beep.h"

/* 粗略毫秒延时（空循环，72MHz 下约 1ms/次，不依赖 SysTick） */
static void Delay_ms_rough(uint32_t ms)
{
    volatile uint32_t i;
    while (ms--)
    {
        for (i = 0; i < 8000; i++)
        {
        }
    }
}

/* 响一声：期间持续输出方波，ms 为响声时长（毫秒） */
static void Beep_once(uint32_t ms)
{
    uint32_t t;
    /* 每 ~0.5ms 翻转一次 -> 约 1kHz 方波；ms 毫秒翻转 2*ms 次 */
    for (t = 0; t < ms * 2; t++)
    {
        BEEP_ALL_ON();
        Delay_ms_rough(1);
        BEEP_ALL_OFF();
        Delay_ms_rough(1);
    }
}

int main(void)
{
    BEEP_GPIO_Config();              /* PA8 + PC0 推挽输出，默认静音 */

    while (1)
    {
        Beep_once(100);              /* 第一声：短 */
        Delay_ms_rough(150);

        Beep_once(100);              /* 第二声：短 */
        Delay_ms_rough(150);

        Beep_once(300);              /* 第三声：长 */
        Delay_ms_rough(1500);        /* 一轮结束，停 1.5s */
    }
}
