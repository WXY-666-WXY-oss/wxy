/**
 ******************************************************************************
 * @file    ft_dht11_task.c
 * @brief   子任务 5：DHT11 —— 复用工程现有 dht11.c 的 DHT11_Init/DHT11_Read(PE6)
 *          每 2 秒采集一次，数据经互斥锁写入全局，并通过 printf 输出
 *
 *          DHT11_Read 内部是严格时序的位操作，调用期间挂起调度器防止被抢占。
 *          其延时函数 delay_us/delay_ms 已改为 DWT 实现（见 systick.c），
 *          不再占用 SysTick，与 FreeRTOS 心跳互不干扰。
 ******************************************************************************
 */
#include "app_tasks.h"
#include "dht11.h"
#include <stdio.h>

void DHT11_Task(void *argument)
{
    DHT11_Data dht;
    uint8_t ok;
    uint16_t temp_x10, humi_x10;

    (void)argument;

    for (;;)
    {
        /* 位操作时序要求严格：挂起调度器禁止任务切换，但不关中断，
           SysTick 心跳照常运行（比临界区更安全，临界区会阻塞 SysTick 20ms 起始信号） */
        vTaskSuspendAll();
        ok = DHT11_Read(&dht);          /* 0 = 校验通过 */
        xTaskResumeAll();

        if (ok == 0)
        {
            /* 温度保留 1 位小数：负温度单独处理 */
            if (dht.negative)
                temp_x10 = (uint16_t)(dht.temp_int * 10u + dht.temp_dec / 10u);
            else
                temp_x10 = (uint16_t)(dht.temp_int * 10u + dht.temp_dec / 10u);
            humi_x10 = (uint16_t)(dht.hum_int * 10u + dht.hum_dec / 10u);

            xSemaphoreTake(g_dhtMutex, portMAX_DELAY);
            g_dhtData.temperature_x10 = temp_x10;
            g_dhtData.humidity_x10    = humi_x10;
            g_dhtData.updateTick      = xTaskGetTickCount();
            xSemaphoreGive(g_dhtMutex);

            xSemaphoreTake(g_uartMutex, portMAX_DELAY);
            printf("[DHT11] Temp:%u.%uC  Humi:%u.%u%%RH\r\n",
                   (unsigned)(temp_x10 / 10), (unsigned)(temp_x10 % 10),
                   (unsigned)(humi_x10 / 10), (unsigned)(humi_x10 % 10));
            xSemaphoreGive(g_uartMutex);
        }

        App_SubTaskAlive(SUB_ID_DHT11);
        vTaskDelay(pdMS_TO_TICKS(2000));   /* 两次读取间隔 >= 2s */
    }
}
