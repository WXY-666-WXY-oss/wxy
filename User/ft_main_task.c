/**
 ******************************************************************************
 * @file    ft_main_task.c
 * @brief   主任务：创建并管理 LED / BEEP / KEY / UART / DHT11 五个子任务
 *          复用 usart1.c 重定向的 printf 作为调试输出
 ******************************************************************************
 */
#include "app_tasks.h"
#include "usart1.h"
#include <stdio.h>

/*---------------------------- 全局通信对象 -----------------------------------*/
QueueHandle_t     g_cmdQueue;
SemaphoreHandle_t g_dhtMutex;
SemaphoreHandle_t g_uartMutex;

TaskHandle_t      g_subTaskHandles[SUBTASK_COUNT];
volatile uint8_t  g_subTaskEnabled[SUBTASK_COUNT];
volatile TickType_t g_subTaskAliveTick[SUBTASK_COUNT];
AppDhtData_t      g_dhtData;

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

static void SubTask_Create(SubTaskId_t id);
static void SubTask_Toggle(SubTaskId_t id);
static void MainTask_Monitor(void);
static void MainTask_PrintStatus(void);
static const char *StateName(eTaskState state);

/* 子任务汇报心跳 */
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

    g_subTaskAliveTick[id] = xTaskGetTickCount();
    g_subTaskEnabled[id] = 1;

    if (xTaskCreate(subDefs[i].func, subDefs[i].name, subDefs[i].stack,
                    NULL, subDefs[i].prio, &g_subTaskHandles[i]) != pdPASS)
    {
        g_subTaskHandles[i] = NULL;
        xSemaphoreTake(g_uartMutex, portMAX_DELAY);
        printf("[MAIN] create %s FAILED!\r\n", subNames[i]);
        xSemaphoreGive(g_uartMutex);
    }
    else
    {
        xSemaphoreTake(g_uartMutex, portMAX_DELAY);
        printf("[MAIN] create %s OK\r\n", subNames[i]);
        xSemaphoreGive(g_uartMutex);
    }
}

/*******************************************************************************
 * @brief  挂起 / 恢复指定子任务
 *******************************************************************************/
static void SubTask_Toggle(SubTaskId_t id)
{
    uint8_t i = (uint8_t)id;
    TaskHandle_t h = g_subTaskHandles[i];

    if (h == NULL)
    {
        SubTask_Create(id);
        return;
    }

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    if (g_subTaskEnabled[i])
    {
        vTaskSuspend(h);
        g_subTaskEnabled[i] = 0;
        printf("[MAIN] %s suspended\r\n", subNames[i]);
    }
    else
    {
        vTaskResume(h);
        g_subTaskEnabled[i] = 1;
        g_subTaskAliveTick[id] = xTaskGetTickCount();
        printf("[MAIN] %s resumed\r\n", subNames[i]);
    }
    xSemaphoreGive(g_uartMutex);
}

/*******************************************************************************
 * @brief  心跳监控：被挂起的任务不检查；运行中的任务超时则删除并重建
 *******************************************************************************/
static void MainTask_Monitor(void)
{
    uint8_t i;
    TickType_t now = xTaskGetTickCount();

    for (i = 0; i < SUBTASK_COUNT; i++)
    {
        if (!g_subTaskEnabled[i] || g_subTaskHandles[i] == NULL)
            continue;

        if ((now - g_subTaskAliveTick[i]) > pdMS_TO_TICKS(SUBTASK_ALIVE_TIMEOUT_MS))
        {
            vTaskSuspend(g_subTaskHandles[i]);
            vTaskDelete(g_subTaskHandles[i]);
            g_subTaskHandles[i] = NULL;

            xSemaphoreTake(g_uartMutex, portMAX_DELAY);
            printf("[MAIN] %s heartbeat timeout, restarting\r\n", subNames[i]);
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
    uint8_t i;
    uint16_t temp, humi;

    xSemaphoreTake(g_dhtMutex, portMAX_DELAY);
    temp = g_dhtData.temperature_x10;
    humi = g_dhtData.humidity_x10;
    xSemaphoreGive(g_dhtMutex);

    xSemaphoreTake(g_uartMutex, portMAX_DELAY);
    printf("\r\n[STATUS] uptime=%lus  DHT11: %u.%uC / %u.%u%%RH\r\n",
           (unsigned long)(xTaskGetTickCount() / configTICK_RATE_HZ),
           (unsigned)(temp / 10), (unsigned)(temp % 10),
           (unsigned)(humi / 10), (unsigned)(humi % 10));
    for (i = 0; i < SUBTASK_COUNT; i++)
    {
        printf("         %-6s : %s\r\n", subNames[i],
               g_subTaskHandles[i] ? StateName(eTaskGetState(g_subTaskHandles[i])) : "NULL");
    }
    xSemaphoreGive(g_uartMutex);
}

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
 * @brief  主任务函数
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
    printf("\r\n========================================\r\n");
    printf(" FreeRTOS MAIN TASK  (5 sub-tasks)      \r\n");
    printf(" K1->LED   K2->BEEP                     \r\n");
    printf(" serial: help status led beep dht       \r\n");
    printf("========================================\r\n");
    xSemaphoreGive(g_uartMutex);

    lastWake = xTaskGetTickCount();

    for (;;)
    {
        if (xQueueReceive(g_cmdQueue, &cmd, pdMS_TO_TICKS(1000)) == pdTRUE)
        {
            switch (cmd)
            {
                case CMD_KEY1:         SubTask_Toggle(SUB_ID_LED);   break;
                case CMD_KEY2:         SubTask_Toggle(SUB_ID_BEEP);  break;
                case CMD_TOGGLE_LED:   SubTask_Toggle(SUB_ID_LED);   break;
                case CMD_TOGGLE_BEEP:  SubTask_Toggle(SUB_ID_BEEP);  break;
                case CMD_TOGGLE_DHT11: SubTask_Toggle(SUB_ID_DHT11); break;
                case CMD_STATUS:       MainTask_PrintStatus();       break;
                default: break;
            }
        }

        MainTask_Monitor();
        vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(1000));
    }
}

/*******************************************************************************
 * @brief  创建通信对象与主任务（在 vTaskStartScheduler 之前调用）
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
    g_dhtData.temperature_x10 = 0;
    g_dhtData.humidity_x10 = 0;
    g_dhtData.updateTick = 0;

    xTaskCreate(MainTask_Task, "MAIN", TASK_STACK_MAIN,
                NULL, TASK_PRIO_MAIN, NULL);
}

/* FreeRTOS 断言失败回调（configASSERT 使用） */
void vAssertCalled(const char *file, uint32_t line)
{
    (void)file;
    (void)line;
    taskDISABLE_INTERRUPTS();
    for (;;);
}
