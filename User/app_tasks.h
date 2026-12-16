/**
 ******************************************************************************
 * @file    app_tasks.h
 * @brief   FreeRTOS 应用任务公共定义
 *          主任务(main task) 管理 5 个子任务：LED / BEEP / KEY / UART / DHT11
 *
 *          复用工程已有驱动：bsp_led.h / bsp_beep.h / bsp_key.h / dht11.h /
 *          systick.h / usart1.h，不新增硬件抽象层。
 *          串口输出复用 usart1.c 里重定向好的 printf。
 ******************************************************************************
 */
#ifndef __APP_TASKS_H
#define __APP_TASKS_H

#include "stm32f10x.h"
#include "FreeRTOS.h"
#include "task.h"
#include "queue.h"
#include "semphr.h"

/*============================= 任务参数 =====================================*/
#define TASK_PRIO_MAIN          4       /* 管理任务优先级最高 */
#define TASK_PRIO_KEY           3
#define TASK_PRIO_UART          2
#define TASK_PRIO_DHT11         2
#define TASK_PRIO_LED           1
#define TASK_PRIO_BEEP          1

#define TASK_STACK_MAIN         256     /* 单位：字(4字节) */
#define TASK_STACK_LED          128
#define TASK_STACK_BEEP         128
#define TASK_STACK_KEY          192
#define TASK_STACK_UART         192
#define TASK_STACK_DHT11        192

#define SUBTASK_COUNT           5
#define SUBTASK_ALIVE_TIMEOUT_MS  3000  /* 超过 3 秒无心跳判定子任务故障 */

/*============================= 数据类型 =====================================*/
typedef enum
{
    SUB_ID_LED = 0,
    SUB_ID_BEEP,
    SUB_ID_KEY,
    SUB_ID_UART,
    SUB_ID_DHT11,
} SubTaskId_t;

/* 命令队列元素：按键/串口把命令交给 main task，由其统一管理子任务 */
typedef enum
{
    CMD_NONE = 0,
    CMD_KEY1,               /* K1：切换 LED 任务挂起/恢复 */
    CMD_KEY2,               /* K2：切换 BEEP 任务挂起/恢复 */
    CMD_TOGGLE_LED,
    CMD_TOGGLE_BEEP,
    CMD_TOGGLE_DHT11,
    CMD_STATUS,             /* 打印系统状态 */
} AppCmd_t;

/* DHT11 共享数据（放大 10 倍存整数，避免 printf 浮点依赖） */
typedef struct
{
    uint16_t temperature_x10;
    uint16_t humidity_x10;
    TickType_t updateTick;
} AppDhtData_t;

/*============================= 全局通信对象 =================================*/
extern QueueHandle_t     g_cmdQueue;
extern SemaphoreHandle_t g_dhtMutex;
extern SemaphoreHandle_t g_uartMutex;
extern TaskHandle_t      g_subTaskHandles[SUBTASK_COUNT];
extern volatile uint8_t  g_subTaskEnabled[SUBTASK_COUNT];
extern volatile TickType_t g_subTaskAliveTick[SUBTASK_COUNT];
extern AppDhtData_t      g_dhtData;

/*============================= 对外函数 =====================================*/
void MainTask_Create(void);           /* main.c 调用：创建通信对象与主任务 */
void App_SubTaskAlive(SubTaskId_t id);/* 子任务汇报心跳 */

void LED_Task(void *argument);
void Beep_Task(void *argument);
void Key_Task(void *argument);
void UART_Task(void *argument);
void DHT11_Task(void *argument);

#endif /* __APP_TASKS_H */
