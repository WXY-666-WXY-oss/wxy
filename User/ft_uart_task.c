/**
 ******************************************************************************
 * @file    ft_uart_task.c
 * @brief   子任务 4：UART —— 复用 usart1.c 的 USART1(PA9/PA10) 与 printf
 *          轮询接收串口命令，解析后通过命令队列交给 main task 统一处理
 *
 *          命令：help / status / led / beep / dht
 ******************************************************************************
 */
#include "app_tasks.h"
#include "usart1.h"
#include <string.h>
#include <stdio.h>

#define UART_RX_BUF_SIZE  64

static void UART_PrintHelp(void)
{
    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    printf("\r\n--- FreeRTOS CMD ---\r\n"
           "help    : show this message\r\n"
           "status  : print system status\r\n"
           "led     : suspend/resume LED task\r\n"
           "beep    : suspend/resume BEEP task\r\n"
           "dht     : suspend/resume DHT11 task\r\n"
           "---------------------\r\n");
    xSemaphoreGive(g_uartMutex);
}

static void UART_ParseCommand(char *buf)
{
    AppCmd_t cmd = CMD_NONE;

    if (strcmp(buf, "help") == 0)
    {
        UART_PrintHelp();
        return;
    }
    else if (strcmp(buf, "status") == 0)      cmd = CMD_STATUS;
    else if (strcmp(buf, "led") == 0)         cmd = CMD_TOGGLE_LED;
    else if (strcmp(buf, "beep") == 0)        cmd = CMD_TOGGLE_BEEP;
    else if (strcmp(buf, "dht") == 0)         cmd = CMD_TOGGLE_DHT11;

    if (cmd != CMD_NONE)
        xQueueSend(g_cmdQueue, &cmd, 0);
    else
    {
        xSemaphoreTake(g_uartMutex, portMAX_DELAY);
        printf("[UART] unknown cmd, type 'help'\r\n");
        xSemaphoreGive(g_uartMutex);
    }
}

void UART_Task(void *argument)
{
    char buf[UART_RX_BUF_SIZE];
    uint8_t idx = 0;

    (void)argument;

    for (;;)
    {
        /* 轮询 USART1 接收数据寄存器（不占用中断） */
        if (USART_GetFlagStatus(USART1, USART_FLAG_RXNE) == SET)
        {
            char ch = (char)USART_ReceiveData(USART1);

            if (ch == '\r' || ch == '\n')
            {
                if (idx > 0)
                {
                    buf[idx] = '\0';
                    UART_ParseCommand(buf);
                    idx = 0;
                }
            }
            else if (idx < UART_RX_BUF_SIZE - 1)
            {
                buf[idx++] = ch;
            }
            else
            {
                idx = 0;   /* 超长命令丢弃 */
            }
        }

        App_SubTaskAlive(SUB_ID_UART);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
