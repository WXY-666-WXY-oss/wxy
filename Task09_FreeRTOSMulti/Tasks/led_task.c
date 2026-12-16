/**
 ******************************************************************************
 * @file    led_task.c
 * @brief   子任务 1：LED 周期闪烁（三种不同节奏），并向主任务汇报心跳
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"

void LED_Task(void *argument)
{
    uint32_t loop = 0;

    (void)argument;

    for (;;)
    {
        loop++;

        /* 以 100ms 为基准：LED0=200ms, LED1=500ms, LED2=1000ms 翻转 */
        if (loop % 2  == 0) BSP_LED_Toggle(0);
        if (loop % 5  == 0) BSP_LED_Toggle(1);
        if (loop % 10 == 0) BSP_LED_Toggle(2);

        App_SubTaskAlive(SUB_ID_LED);
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}
