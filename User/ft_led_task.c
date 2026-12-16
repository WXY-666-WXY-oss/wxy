/**
 ******************************************************************************
 * @file    ft_led_task.c
 * @brief   子任务 1：LED —— 复用 bsp_led.c 的 LED_RGB()，七色流水灯
 ******************************************************************************
 */
#include "app_tasks.h"
#include "bsp_led.h"

/* 红 -> 绿 -> 蓝 -> 黄 -> 品红 -> 青 -> 白，1=亮 0=灭 */
static const uint8_t color[7][3] =
{
    {1,0,0}, {0,1,0}, {0,0,1},
    {1,1,0}, {1,0,1}, {0,1,1}, {1,1,1}
};

void LED_Task(void *argument)
{
    uint8_t step = 0;

    (void)argument;

    for (;;)
    {
        LED_RGB(color[step][0], color[step][1], color[step][2]);
        step = (step + 1) % 7;

        App_SubTaskAlive(SUB_ID_LED);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
