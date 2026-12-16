/**
 ******************************************************************************
 * @file    ft_beep_task.c
 * @brief   子任务 2：BEEP —— 复用 bsp_beep.h 的 BEEP_ALL_ON/OFF
 *          不启动 TIM2 中断（避免 FreeRTOS 之外的中断源），由任务本身定时鸣叫
 ******************************************************************************
 */
#include "app_tasks.h"
#include "bsp_beep.h"

void Beep_Task(void *argument)
{
    uint32_t value;
    uint32_t times;
    uint32_t i;

    (void)argument;
    BEEP_ALL_OFF();

    for (;;)
    {
        /* 等待通知：超时 2 秒则短鸣一次；收到通知则按通知值连续鸣叫 */
        if (xTaskNotifyWait(0x00, 0xFFFFFFFF, &value, pdMS_TO_TICKS(2000)) == pdTRUE)
        {
            times = value & 0xFF;
            if (times == 0) times = 1;
            for (i = 0; i < times; i++)
            {
                BEEP_ALL_ON();
                vTaskDelay(pdMS_TO_TICKS(80));
                BEEP_ALL_OFF();
                vTaskDelay(pdMS_TO_TICKS(80));
            }
        }
        else
        {
            BEEP_ALL_ON();
            vTaskDelay(pdMS_TO_TICKS(30));
            BEEP_ALL_OFF();
        }

        App_SubTaskAlive(SUB_ID_BEEP);
    }
}
