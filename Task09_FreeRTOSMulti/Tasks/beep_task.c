/**
 ******************************************************************************
 * @file    beep_task.c
 * @brief   子任务 2：蜂鸣器控制
 *          平时每 2 秒短鸣一次；收到任务通知时按通知值连续鸣叫指定次数
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"

void Beep_Task(void *argument)
{
    uint32_t value;
    uint32_t times;
    uint32_t i;

    (void)argument;
    BSP_Beep_Off();

    for (;;)
    {
        /* 等待通知，2 秒超时；无通知则周期性短鸣 */
        if (xTaskNotifyWait(0x00, 0xFFFFFFFF, &value, pdMS_TO_TICKS(2000)) == pdTRUE)
        {
            times = value & 0xFF;
            if (times == 0) times = 1;
            for (i = 0; i < times; i++)
            {
                BSP_Beep_On();
                vTaskDelay(pdMS_TO_TICKS(80));
                BSP_Beep_Off();
                vTaskDelay(pdMS_TO_TICKS(80));
            }
        }
        else
        {
            BSP_Beep_On();
            vTaskDelay(pdMS_TO_TICKS(30));
            BSP_Beep_Off();
        }

        App_SubTaskAlive(SUB_ID_BEEP);
    }
}
