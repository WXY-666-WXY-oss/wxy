/**
 ******************************************************************************
 * @file    uart_task.c
 * @brief   子任务 4：串口命令解析
 *          help / status / led / beep / dht     命令均发给 main task 统一处理
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"
#include <string.h>

#define UART_BUF_SIZE   64

static void UART_PrintHelp(void)
{
    const char *help =
        "\r\n--- FreeRTOS CMD ---\r\n"
        "help    : show this message\r\n"
        "status  : print system status\r\n"
        "led     : suspend/resume LED task\r\n"
        "beep    : suspend/resume BEEP task\r\n"
        "dht     : suspend/resume DHT11 task\r\n"
        "---------------------\r\n";

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    BSP_USART_SendString(help);
    xSemaphoreGive(g_uartMutex);
}

/*******************************************************************************
 * @brief  解析一行命令
 *******************************************************************************/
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
        BSP_USART_SendString("[UART] unknown cmd, type 'help'\r\n");
        xSemaphoreGive(g_uartMutex);
    }
}

/*******************************************************************************
 * @brief  串口任务主循环：轮询接收字符，按回车/换行结束一条命令
 *******************************************************************************/
void UART_Task(void *argument)
{
    char buf[UART_BUF_SIZE];
    uint8_t idx = 0;

    (void)argument;

    for (;;)
    {
        if (USART_GetFlagStatus(DEBUG_USART, USART_FLAG_RXNE) == SET)
        {
            char ch = (char)USART_ReceiveData(DEBUG_USART);

            if (ch == '\r' || ch == '\n')
            {
                if (idx > 0)
                {
                    buf[idx] = '\0';
                    UART_ParseCommand(buf);
                    idx = 0;
                }
            }
            else if (idx < UART_BUF_SIZE - 1)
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
