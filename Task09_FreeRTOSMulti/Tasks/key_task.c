/**
 ******************************************************************************
 * @file    key_task.c
 * @brief   子任务 3：按键扫描（20ms 周期 + 边沿检测），
 *          按键事件通过队列交给 main task 处理，不直接控制硬件
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"

void Key_Task(void *argument)
{
    uint8_t last[KEY_COUNT] = {0, 0, 0};
    uint8_t now[KEY_COUNT];
    uint8_t i;
    AppCmd_t cmd;

    (void)argument;

    for (;;)
    {
        for (i = 0; i < KEY_COUNT; i++)
        {
            now[i] = BSP_Key_Read(i);

            /* 上升沿：只在“未按下 -> 按下”时发送一次命令 */
            if (now[i] && !last[i])
            {
                if (i == 0)      cmd = CMD_KEY1;
                else if (i == 1) cmd = CMD_KEY2;
                else             cmd = CMD_KEY3;

                /* 队列满则丢弃，不阻塞任务 */
                xQueueSend(g_cmdQueue, &cmd, 0);
            }
            last[i] = now[i];
        }

        App_SubTaskAlive(SUB_ID_KEY);
        vTaskDelay(pdMS_TO_TICKS(20));   /* 20ms 消抖周期 */
    }
}
