/**
 ******************************************************************************
 * @file    FreeRTOSConfig.h
 * @brief   FreeRTOS 配置（STM32F103ZE / Cortex-M3 / 72MHz / 64KB RAM）
 *          适用于 Keil MDK + FreeRTOS v10.5.1（RVDS/ARM_CM3 端口）
 ******************************************************************************
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#include "stm32f10x.h"

/*---------------------------- 基础配置 ---------------------------------------*/
#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  1
#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_TICKLESS_IDLE                 0

#define configCPU_CLOCK_HZ                      ( 72000000UL )
#define configTICK_RATE_HZ                      ( 1000 )          /* 1ms 节拍 */
#define configMAX_PRIORITIES                    ( 5 )
#define configMINIMAL_STACK_SIZE                ( (uint16_t)128 ) /* 单位：字 */
#define configMAX_TASK_NAME_LEN                 ( 16 )
#define configUSE_16_BIT_TICKS                  0
#define configIDLE_SHOULD_YIELD                 1

/*---------------------------- 内存管理 ---------------------------------------*/
#define configTOTAL_HEAP_SIZE                   ( (size_t)( 16 * 1024 ) )
#define configHEAP_CLEAR_MEMORY_ON_FREE         1
#define configUSE_MALLOC_FAILED_HOOK            0

/*---------------------------- 同步与通信 -------------------------------------*/
#define configUSE_MUTEXES                       1
#define configUSE_RECURSIVE_MUTEXES             1
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_QUEUE_SETS                    0
#define configUSE_TASK_NOTIFICATIONS            1
#define configQUEUE_REGISTRY_SIZE               0

/*---------------------------- 软件定时器 -------------------------------------*/
#define configUSE_TIMERS                        1
#define configTIMER_TASK_PRIORITY               ( 2 )
#define configTIMER_QUEUE_LENGTH                5
#define configTIMER_TASK_STACK_DEPTH            ( 128 )

/*---------------------------- 可选 API ---------------------------------------*/
#define INCLUDE_vTaskSuspend                    1   /* 挂起/恢复子任务需要 */
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_vTaskDelayUntil                 1
#define INCLUDE_xTaskGetSchedulerState          1
#define INCLUDE_xTaskGetCurrentTaskHandle       1
#define INCLUDE_xTaskGetHandle                  0
#define INCLUDE_eTaskGetState                   1   /* 主任务查询子任务状态需要 */
#define INCLUDE_uxTaskGetStackHighWaterMark     1
#define INCLUDE_vTaskDelete                     1

/*---------------------------- 中断优先级 -------------------------------------*/
#define configPRIO_BITS                         4   /* STM32F103 使用 4 位优先级 */
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY         15
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY    5

#define configKERNEL_INTERRUPT_PRIORITY \
        ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
        ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << (8 - configPRIO_BITS) )

/*---------------------------- 断言 -------------------------------------------*/
extern void vAssertCalled( const char *file, uint32_t line );
#define configASSERT( x )   do { if ( ( x ) == 0 ) vAssertCalled( __FILE__, __LINE__ ); } while ( 0 )

/*---------------------------- Keil/CMSIS 向量表映射 ---------------------------*/
/* RVDS/ARM_CM3 端口的中断处理函数映射到启动文件里的符号名 */
#define vPortSVCHandler         SVC_Handler
#define xPortPendSVHandler      PendSV_Handler
#define xPortSysTickHandler     SysTick_Handler

#endif /* FREERTOS_CONFIG_H */
