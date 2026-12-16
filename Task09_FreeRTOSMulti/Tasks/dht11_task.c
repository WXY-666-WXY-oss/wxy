/**
 ******************************************************************************
 * @file    dht11_task.c
 * @brief   子任务 5：DHT11 温湿度采集（每 2 秒一次）
 *          数据经互斥锁写入全局 g_dhtData，并通过串口输出
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"
#include <stdio.h>

/* 等待总线电平变为另一种状态，超时返回 0 */
static uint8_t WaitLevelChange(uint8_t level, uint32_t maxUs)
{
    uint32_t cnt = 0;

    while (BSP_DHT11_Read() == level)
    {
        BSP_Delay_us(1);
        if (++cnt > maxUs) return 0;
    }
    return 1;
}

/*******************************************************************************
 * @brief  DHT11 单总线读取 5 字节（湿度整数/小数、温度整数/小数、校验和）
 * @note   整个读取过程进入临界区，避免任务切换破坏严格的时序
 *******************************************************************************/
static BaseType_t DHT11_ReadRaw(uint8_t *buf)
{
    uint8_t i, mask, byte;

    taskENTER_CRITICAL();

    /* 主机起始信号：拉低 18ms，再拉高 20~40us */
    BSP_DHT11_IO_Out();
    BSP_DHT11_Write(0);
    BSP_Delay_us(18000);
    BSP_DHT11_Write(1);
    BSP_Delay_us(30);
    BSP_DHT11_IO_In();          /* 切换为输入，等待 DHT11 响应 */

    /* DHT11 响应：80us 低电平 + 80us 高电平 */
    if (!WaitLevelChange(1, 150) ||
        !WaitLevelChange(0, 150) ||
        !WaitLevelChange(1, 150))
    {
        taskEXIT_CRITICAL();
        return pdFAIL;
    }

    /* 读取 40 位数据 */
    for (i = 0; i < 5; i++)
    {
        byte = 0;
        for (mask = 0x80; mask != 0; mask >>= 1)
        {
            if (!WaitLevelChange(0, 150))   /* 每位前导低电平约 50us */
            {
                taskEXIT_CRITICAL();
                return pdFAIL;
            }
            BSP_Delay_us(40);               /* 26~28us=0, 70us=1 */
            if (BSP_DHT11_Read()) byte |= mask;
            if (!WaitLevelChange(1, 150))   /* 等待本位高电平结束 */
            {
                taskEXIT_CRITICAL();
                return pdFAIL;
            }
        }
        buf[i] = byte;
    }

    /* 释放总线 */
    BSP_DHT11_IO_Out();
    BSP_DHT11_Write(1);
    taskEXIT_CRITICAL();

    /* 校验和 */
    if ((uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]) != buf[4])
        return pdFAIL;

    return pdPASS;
}

/*******************************************************************************
 * @brief  DHT11 子任务
 *******************************************************************************/
void DHT11_Task(void *argument)
{
    uint8_t buf[5];
    char msg[72];

    (void)argument;

    for (;;)
    {
        if (DHT11_ReadRaw(buf) == pdPASS)
        {
            xSemaphoreTake(g_dhtMutex, portMAX_DELAY);
            g_dhtData.humidity    = buf[0];
            g_dhtData.temperature = buf[2];
            g_dhtData.updateTick  = xTaskGetTickCount();
            xSemaphoreGive(g_dhtMutex);

            snprintf(msg, sizeof(msg),
                     "[DHT11] Humidity=%u%%  Temperature=%uC\r\n",
                     (unsigned)buf[0], (unsigned)buf[2]);
            xSemaphoreTake(g_uartMutex, portMAX_DELAY);
            BSP_USART_SendString(msg);
            xSemaphoreGive(g_uartMutex);
        }

        App_SubTaskAlive(SUB_ID_DHT11);
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}
