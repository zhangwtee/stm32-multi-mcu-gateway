#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

/* STM32F407VG / FreeRTOS V10.5.1 / heap_4 / ARM_CM4F
 * 主频 168MHz（HSE 8MHz），SRAM 128KB，Flash 1MB */

/* 基础配置 */
#define configUSE_PREEMPTION                       1
#define configUSE_TIME_SLICING                     1
#define configUSE_PORT_OPTIMISED_TASK_SELECTION    1   /* 用 CLZ 指令选最高优先级任务 */
#define configUSE_TICKLESS_IDLE                    0
#define configCPU_CLOCK_HZ                         ( ( unsigned long ) 168000000 )
#define configTICK_RATE_HZ                         ( ( TickType_t ) 1000 )   /* 1 tick = 1ms */
#define configMAX_PRIORITIES                       ( 5 )
#define configMINIMAL_STACK_SIZE                   ( ( unsigned short ) 128 )  /* 单位：字 */
#define configMAX_TASK_NAME_LEN                    ( 16 )
#define configUSE_16_BIT_TICKS                     0
#define configIDLE_SHOULD_YIELD                    1

/* 内存管理 */
#define configSUPPORT_DYNAMIC_ALLOCATION           1
#define configSUPPORT_STATIC_ALLOCATION            0
#define configTOTAL_HEAP_SIZE                      ( ( size_t ) ( 48 * 1024 ) )
#define configUSE_MALLOC_FAILED_HOOK               1   /* 钩子见 User/main.c */
#define configCHECK_FOR_STACK_OVERFLOW             2   /* 钩子见 User/main.c */
#define configUSE_MUTEXES                          1
#define configUSE_RECURSIVE_MUTEXES                0
#define configUSE_COUNTING_SEMAPHORES              1
#define configUSE_QUEUE_SETS                       0
#define configQUEUE_REGISTRY_SIZE                  0
#define configUSE_APPLICATION_TASK_TAG             0
#define configUSE_TASK_NOTIFICATIONS               1

/* 钩子（置 1 需在 User/main.c 实现） */
#define configUSE_IDLE_HOOK                        0
#define configUSE_TICK_HOOK                        0

/* 运行时统计 / 协程 / 软件定时器 */
#define configUSE_TRACE_FACILITY                   0
#define configGENERATE_RUN_TIME_STATS              0
#define configUSE_CO_ROUTINES                      0
#define configMAX_CO_ROUTINE_PRIORITIES            ( 2 )
#define configUSE_TIMERS                           0
#define configTIMER_TASK_PRIORITY                  ( configMAX_PRIORITIES - 1 )
#define configTIMER_QUEUE_LENGTH                   10
#define configTIMER_TASK_STACK_DEPTH               ( configMINIMAL_STACK_SIZE * 2 )

/* 可选 API */
#define INCLUDE_vTaskPrioritySet                   1
#define INCLUDE_uxTaskPriorityGet                  1
#define INCLUDE_vTaskDelete                        1
#define INCLUDE_vTaskSuspend                       1
#define INCLUDE_xTaskResumeFromISR                 1
#define INCLUDE_vTaskDelayUntil                    1
#define INCLUDE_vTaskDelay                         1
#define INCLUDE_eTaskGetState                      1
#define INCLUDE_xTaskGetSchedulerState             1   /* SysTick_Handler 和 Delay_ms 用 */
#define INCLUDE_xTaskGetCurrentTaskHandle          1

/* 断言：关中断死循环，调试时在此打断点；不要用 printf（会链入半主机库） */
void vAssertCalled( const char * pcFile, unsigned long ulLine );
#define configASSERT( x )   do { if( ( x ) == 0 ) vAssertCalled( __FILE__, __LINE__ ); } while( 0 )

/* 中断优先级：NVIC 分组用 NVIC_PriorityGroup_4 */
#ifdef __NVIC_PRIO_BITS
    #define configPRIO_BITS                         __NVIC_PRIO_BITS
#else
    #define configPRIO_BITS                         4
#endif
#define configLIBRARY_LOWEST_INTERRUPT_PRIORITY      15  /* SysTick/PendSV */
#define configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY 5   /* 5~15 可调 ...FromISR() API */
#define configKERNEL_INTERRUPT_PRIORITY \
    ( configLIBRARY_LOWEST_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )
#define configMAX_SYSCALL_INTERRUPT_PRIORITY \
    ( configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY << ( 8 - configPRIO_BITS ) )

/* 中断入口映射：User/stm32f4xx_it.c 里同名的 SVC/PendSV 必须注释掉 */
#define xPortPendSVHandler                          PendSV_Handler
#define vPortSVCHandler                             SVC_Handler

#endif /* FREERTOS_CONFIG_H */
