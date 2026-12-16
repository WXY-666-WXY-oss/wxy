/**
 ******************************************************************************
 * @file    app_tasks.h
 * @brief   应用任务公共定义：优先级、栈、通信对象、任务接口
 *
 *          架构：main task 创建并管理 5 个子任务
 *              LED / BEEP / KEY / UART / DHT11
 ******************************************************************************
 */
#ifndef __APP_TASKS_H
#define __APP_TASKS_H

#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"
#include "stdint.h"

/*============================= 任务参数 =====================================*/
#define TASK_PRIO_MAIN          4       /* 管理任务优先级最高 */
#define TASK_PRIO_KEY           3
#define TASK_PRIO_UART          2
#define TASK_PRIO_DHT11         2
#define TASK_PRIO_LED           1
#define TASK_PRIO_BEEP          1

#define TASK_STACK_MAIN         256     /* 单位：字(4字节)，非字节 */
#define TASK_STACK_LED          128
#define TASK_STACK_BEEP         128
#define TASK_STACK_KEY          192
#define TASK_STACK_UART         192
#define TASK_STACK_DHT11        256

#define SUBTASK_COUNT           5
#define SUBTASK_ALIVE_TIMEOUT_MS  3000  /* 超过 3 秒无心跳则判定子任务故障 */

/*============================= 数据类型 =====================================*/
/* 子任务编号，也是各数组的索引 */
typedef enum
{
    SUB_ID_LED = 0,
    SUB_ID_BEEP,
    SUB_ID_KEY,
    SUB_ID_UART,
    SUB_ID_DHT11,
} SubTaskId_t;

/* 命令队列元素：按键和串口统一把命令发给 main task，由其管理子任务 */
typedef enum
{
    CMD_NONE = 0,
    CMD_KEY1,               /* 按键1：切换 LED 任务挂起/恢复 */
    CMD_KEY2,               /* 按键2：切换 BEEP 任务挂起/恢复 */
    CMD_KEY3,               /* 按键3：切换 DHT11 任务挂起/恢复 */
    CMD_TOGGLE_LED,
    CMD_TOGGLE_BEEP,
    CMD_TOGGLE_DHT11,
    CMD_STATUS,             /* 打印系统状态 */
} AppCmd_t;

/* DHT11 共享数据，访问时必须持有 g_dhtMutex */
typedef struct
{
    uint8_t  humidity;      /* 湿度整数部分，% */
    uint8_t  temperature;   /* 温度整数部分，℃ */
    TickType_t updateTick;  /* 最近一次成功采集的 tick */
} DHT11_Data_t;

/*============================= 全局通信对象 =================================*/
extern QueueHandle_t    g_cmdQueue;                       /* 命令队列 */
extern SemaphoreHandle_t g_dhtMutex;                      /* DHT11 数据互斥锁 */
extern SemaphoreHandle_t g_uartMutex;                     /* 串口发送互斥锁 */
extern TaskHandle_t      g_subTaskHandles[SUBTASK_COUNT];  /* 子任务句柄 */
extern volatile uint8_t  g_subTaskEnabled[SUBTASK_COUNT];  /* 1=运行 0=挂起 */
extern volatile TickType_t g_subTaskAliveTick[SUBTASK_COUNT];/* 心跳时间戳 */
extern DHT11_Data_t      g_dhtData;

/*============================= 对外函数 =====================================*/
/* 创建主任务（main.c 调用），主任务内部再创建五个子任务 */
void MainTask_Create(void);

/* 子任务向主任务汇报存活 */
void App_SubTaskAlive(SubTaskId_t id);

/* 五个子任务入口函数 */
void LED_Task(void *argument);
void Beep_Task(void *argument);
void Key_Task(void *argument);
void UART_Task(void *argument);
void DHT11_Task(void *argument);

#endif /* __APP_TASKS_H */
