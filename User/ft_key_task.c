/**
 ******************************************************************************
 * @file    ft_key_task.c
 * @brief   子任务 3：KEY —— 复用 bsp_key.c 的 KEY1_PressEvent/KEY2_PressEvent
 *          按键事件通过命令队列交给 main task，不直接控制硬件
 ******************************************************************************
 */
#include "app_tasks.h"
#include "bsp_key.h"

void Key_Task(void *argument)
{
    AppCmd_t cmd;

    (void)argument;

    for (;;)
    {
        /* KEY1_PressEvent 内部已做消抖，返回 1 表示一次新的按下 */
        if (KEY1_PressEvent())
        {
            cmd = CMD_KEY1;
            xQueueSend(g_cmdQueue, &cmd, 0);
        }

        if (KEY2_PressEvent())
        {
            cmd = CMD_KEY2;
            xQueueSend(g_cmdQueue, &cmd, 0);
        }

        App_SubTaskAlive(SUB_ID_KEY);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
