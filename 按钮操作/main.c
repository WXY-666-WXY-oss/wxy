/**
 * @file     main.c
 * @brief    野火「指南者」—— 一个 main() 同时处理 K1 / K2 两个按钮
 *
 * 功能：
 *   1. 按下 RESET（NRST）复位后：蜂鸣器常响，RGB 三个 LED 常亮
 *   2. 按下 K1（KEY1，PA0）：LED 全部熄灭（蜂鸣器不受影响）
 *   3. 按下 K2（KEY2，PC13）：蜂鸣器停止响（LED 不受影响）
 *
 * 模块化结构（文件平级放在 D:\WXY 下）：
 *   main.c       only 主函数与业务逻辑
 *   bsp_led.c/h  RGB LED 驱动（PB5/PB0/PB1，低电平亮）
 *   bsp_beep.c/h 蜂鸣器驱动（PA8，高电平响）
 *   bsp_key.c/h  两个按键驱动（PA0/PC13，按下为高，软件消抖）
 *
 * 未使用任何定时器：无 TIMx、无 SysTick（不依赖 bsp_delay.c）。
 */
#include "stm32f10x.h"
#include "bsp_led.h"
#include "bsp_beep.h"
#include "bsp_key.h"

int main(void)
{
    /* 各模块自初始化 */
    LED_GPIO_Config();
    BEEP_GPIO_Config();
    KEY_GPIO_Config();

    /* RESET 复位后的初始状态：蜂鸣器常响 + RGB LED 常亮 */
    BEEP_ON();
    LED_RGB(1, 1, 1);

    /* 一个主循环同时轮询两个按键，互不干扰 */
    while (1)
    {
        if (KEY1_PressEvent())      /* K1：只灭 LED */
        {
            LED_RGB(0, 0, 0);
        }

        if (KEY2_PressEvent())      /* K2：只关蜂鸣器 */
        {
            BEEP_OFF();
        }
    }
}
