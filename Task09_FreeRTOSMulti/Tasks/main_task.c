/**
 ******************************************************************************
 * @file    main_task.c
 * @brief   主任务：创建并管理 LED / BEEP / KEY / UART / DHT11 五个子任务
 *
 *          管理职能：
 *            1. 统一创建子任务
 *            2. 接收按键/串口命令，挂起或恢复指定子任务
 *            3. 周期性检查子任务心跳，超时则自动重启
 *            4. 周期性输出系统运行状态
 ******************************************************************************
 */
#include "bsp.h"
#include "app_tasks.h"
#include <stdio.h>

/*---------------------------- 全局通信对象 -----------------------------------*/
QueueHandle_t     g_cmdQueue;
SemaphoreHandle_t g_dhtMutex;
SemaphoreHandle_t g_uartMutex;

TaskHandle_t      g_subTaskHandles[SUBTASK_COUNT];
volatile uint8_t  g_subTaskEnabled[SUBTASK_COUNT];
volatile TickType_t g_subTaskAliveTick[SUBTASK_COUNT];
DHT11_Data_t      g_dhtData;

/*---------------------------- 子任务描述表 -----------------------------------*/
typedef struct
{
    TaskFunction_t func;
    const char    *name;
    uint16_t       stack;
    UBaseType_t    prio;
} SubTaskDef_t;

static const SubTaskDef_t subDefs[SUBTASK_COUNT] =
{
    { LED_Task,   "LED",   TASK_STACK_LED,   TASK_PRIO_LED   },
    { Beep_Task,  "BEEP",  TASK_STACK_BEEP,  TASK_PRIO_BEEP  },
    { Key_Task,   "KEY",   TASK_STACK_KEY,   TASK_PRIO_KEY   },
    { UART_Task,  "UART",  TASK_STACK_UART,  TASK_PRIO_UART  },
    { DHT11_Task, "DHT11", TASK_STACK_DHT11, TASK_PRIO_DHT11 },
};

static const char * const subNames[SUBTASK_COUNT] =
{
    "LED", "BEEP", "KEY", "UART", "DHT11"
};

/*---------------------------- 内部函数声明 -----------------------------------*/
static void SubTask_Create(SubTaskId_t id);
static void SubTask_Toggle(SubTaskId_t id);
static void MainTask_Monitor(void);
static void MainTask_PrintStatus(void);
static const char *StateName(eTaskState state);

/*******************************************************************************
 * @brief  子任务调用：更新自己的心跳时间戳
 *******************************************************************************/
void App_SubTaskAlive(SubTaskId_t id)
{
    if ((uint8_t)id < SUBTASK_COUNT)
        g_subTaskAliveTick[id] = xTaskGetTickCount();
}

/*******************************************************************************
 * @brief  创建一个子任务（初次创建或故障重启时调用）
 *******************************************************************************/
static void SubTask_Create(SubTaskId_t id)
{
    uint8_t i = (uint8_t)id;
    char msg[64];

    g_subTaskAliveTick[id] = xTaskGetTickCount();
    g_subTaskEnabled[id] = 1;

    if (xTaskCreate(subDefs[i].func,
                    subDefs[i].name,
                    subDefs[i].stack,
                    NULL,
                    subDefs[i].prio,
                    &g_subTaskHandles[i]) != pdPASS)
    {
        g_subTaskHandles[i] = NULL;
        snprintf(msg, sizeof(msg), "[MAIN] create %s FAILED!\r\n", subNames[i]);
    }
    else
    {
        snprintf(msg, sizeof(msg), "[MAIN] create %s OK\r\n", subNames[i]);
    }

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    BSP_USART_SendString(msg);
    xSemaphoreGive(g_uartMutex);
}

/*******************************************************************************
 * @brief  挂起 / 恢复指定子任务
 *******************************************************************************/
static void SubTask_Toggle(SubTaskId_t id)
{
    uint8_t i = (uint8_t)id;
    TaskHandle_t h = g_subTaskHandles[i];
    char msg[64];

    if (h == NULL)
    {
        SubTask_Create(id);
        return;
    }

    if (g_subTaskEnabled[i])
    {
        vTaskSuspend(h);
        g_subTaskEnabled[i] = 0;
        snprintf(msg, sizeof(msg), "[MAIN] %s suspended\r\n", subNames[i]);
    }
    else
    {
        vTaskResume(h);
        g_subTaskEnabled[i] = 1;
        g_subTaskAliveTick[id] = xTaskGetTickCount();
        snprintf(msg, sizeof(msg), "[MAIN] %s resumed\r\n", subNames[i]);
    }

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    BSP_USART_SendString(msg);
    xSemaphoreGive(g_uartMutex);
}

/*******************************************************************************
 * @brief  心跳监控：被挂起的任务不检查；运行中的任务超时则删除并重建
 *******************************************************************************/
static void MainTask_Monitor(void)
{
    uint8_t i;
    TickType_t now = xTaskGetTickCount();
    char msg[64];

    for (i = 0; i < SUBTASK_COUNT; i++)
    {
        if (!g_subTaskEnabled[i] || g_subTaskHandles[i] == NULL)
            continue;

        if ((now - g_subTaskAliveTick[i]) > pdMS_TO_TICKS(SUBTASK_ALIVE_TIMEOUT_MS))
        {
            vTaskSuspend(g_subTaskHandles[i]);
            vTaskDelete(g_subTaskHandles[i]);
            g_subTaskHandles[i] = NULL;

            snprintf(msg, sizeof(msg),
                     "[MAIN] %s heartbeat timeout, restarting\r\n", subNames[i]);
            xSemaphoreTake(g_uartMutex, portMAX_DELAY);
            BSP_USART_SendString(msg);
            xSemaphoreGive(g_uartMutex);

            SubTask_Create((SubTaskId_t)i);
        }
    }
}

/*******************************************************************************
 * @brief  打印系统运行状态
 *******************************************************************************/
static void MainTask_PrintStatus(void)
{
    char line[160];
    uint8_t humi, temp;
    uint8_t i;

    xSemaphoreTake(g_dhtMutex, portMAX_DELAY);
    humi = g_dhtData.humidity;
    temp = g_dhtData.temperature;
    xSemaphoreGive(g_dhtMutex);

    snprintf(line, sizeof(line),
             "\r\n[STATUS] uptime=%lus  DHT11: %u%%RH / %uC\r\n",
             (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ),
             (unsigned)humi, (unsigned)temp);

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    BSP_USART_SendString(line);
    for (i = 0; i < SUBTASK_COUNT; i++)
    {
        snprintf(line, sizeof(line), "         %-6s : %s\r\n",
                 subNames[i],
                 g_subTaskHandles[i] ? StateName(eTaskGetState(g_subTaskHandles[i])) : "NULL");
        BSP_USART_SendString(line);
    }
    xSemaphoreGive(g_uartMutex);
}

/*******************************************************************************
 * @brief  eTaskState 转字符串
 *******************************************************************************/
static const char *StateName(eTaskState state)
{
    switch (state)
    {
        case eRunning:   return "Running";
        case eReady:     return "Ready";
        case eBlocked:   return "Blocked";
        case eSuspended: return "Suspended";
        case eDeleted:   return "Deleted";
        default:         return "Unknown";
    }
}

/*******************************************************************************
 * @brief  主任务函数：创建子任务 + 命令处理 + 监控
 *******************************************************************************/
void MainTask_Task(void *argument)
{
    AppCmd_t cmd;
    TickType_t lastWake;
    uint8_t i;

    (void)argument;

    for (i = 0; i < SUBTASK_COUNT; i++)
        SubTask_Create((SubTaskId_t)i);

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    BSP_USART_SendString("\r\n========================================\r\n");
    BSP_USART_SendString(" FreeRTOS MAIN TASK  (5 sub-tasks)      \r\n");
    BSP_USART_SendString(" CMD: help | status | led | beep | dht  \r\n");
    BSP_USART_SendString(" KEY1->LED  KEY2->BEEP  KEY3->DHT11     \r\n");
    BSP_USART_SendString("========================================\r\n");
    xSemaphoreGive(g_uartMutex);

    lastWake = xTaskGetTickCount();

    for (;;)
    {
        /* 等待命令（按键或串口），最长阻塞 1 秒 */
        if (xQueueReceive(g_cmdQueue, &cmd, pdMS_TO_TICKS(1000)) == pdTRUE)
        {
            switch (cmd)
            {
                case CMD_KEY1:        SubTask_Toggle(SUB_ID_LED);   break;
                case CMD_KEY2:        SubTask_Toggle(SUB_ID_BEEP);  break;
                case CMD_KEY3:        SubTask_Toggle(SUB_ID_DHT11); break;
                case CMD_TOGGLE_LED:  SubTask_Toggle(SUB_ID_LED);   break;
                case CMD_TOGGLE_BEEP: SubTask_Toggle(SUB_ID_BEEP);  break;
                case CMD_TOGGLE_DHT11:SubTask_Toggle(SUB_ID_DHT11); break;
                case CMD_STATUS:      MainTask_PrintStatus();       break;
                default: break;
            }
        }

        /* 每秒检查一次子任务健康状态 */
        MainTask_Monitor();
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(1000));
    }
}

/*******************************************************************************
 * @brief  创建通信对象和主任务（在 vTaskStartScheduler 之前调用）
 *******************************************************************************/
void MainTask_Create(void)
{
    uint8_t i;

    g_cmdQueue = xQueueCreate(10, sizeof(AppCmd_t));
    configASSERT(g_cmdQueue != NULL);

    g_dhtMutex = xSemaphoreCreateMutex();
    g_uartMutex = xSemaphoreCreateMutex();
    configASSERT(g_dhtMutex != NULL);
    configASSERT(g_uartMutex != NULL);

    for (i = 0; i < SUBTASK_COUNT; i++)
    {
        g_subTaskHandles[i] = NULL;
        g_subTaskEnabled[i] = 0;
        g_subTaskAliveTick[i] = 0;
    }
    g_dhtData.humidity = 0;
    g_dhtData.temperature = 0;
    g_dhtData.updateTick = 0;

    xTaskCreate(MainTask_Task, "MAIN", TASK_STACK_MAIN,
                NULL, TASK_PRIO_MAIN, NULL);
}
