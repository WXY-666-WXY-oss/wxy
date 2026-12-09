#include "stm32f10x.h"
#include "bsp_led.h"

/* 简易毫秒级延时（72MHz 主频下粗略延时；精确场合请用 SysTick） */
static void Delay_ms(uint32_t ms)
{
    volatile uint32_t i;
    while (ms--) {
        for (i = 0; i < 7200; i++) {
            __NOP();
        }
    }
}

int main(void)
{
    LED_GPIO_Config();

    while (1) {
        LED_RGB(1, 0, 0);   /* 红 */
        Delay_ms(1000);

        LED_RGB(0, 1, 0);   /* 绿 */
        Delay_ms(1000);

        LED_RGB(0, 0, 1);   /* 蓝 */
        Delay_ms(1000);

        LED_RGB(1, 1, 0);   /* 红 + 绿 -> 黄色 */
        Delay_ms(1000);

        LED_RGB(1, 0, 1);   /* 红 + 蓝 -> 品红 */
        Delay_ms(1000);

        LED_RGB(0, 1, 1);   /* 绿 + 蓝 -> 青色 */
        Delay_ms(1000);

        LED_RGB(1, 1, 1);   /* 红 + 绿 + 蓝 -> 白色 */
        Delay_ms(1000);
    }
}
