#include "stm32f4xx_it.h"
#include "FreeRTOS.h"
#include "task.h"

/******************************************************************************/
/*            Cortex-M4 Processor Exceptions Handlers                         */
/******************************************************************************/

void NMI_Handler(void)
{
}

void HardFault_Handler(void)
{
  /* 硬件错误：死循环，调试时在这里打断点看是哪个任务/哪条指令触发的 */
  while (1)
  {
  }
}

void MemManage_Handler(void)
{
  while (1)
  {
  }
}

void BusFault_Handler(void)
{
  while (1)
  {
  }
}

void UsageFault_Handler(void)
{
  while (1)
  {
  }
}

/* 下面三个中断入口已经交给 FreeRTOS 的 port.c 了（见 FreeRTOSConfig.h 里的
   #define xPortPendSVHandler PendSV_Handler / vPortSVCHandler SVC_Handler），
   这里必须注释掉，否则和 port.c 里的定义重复。 */
/*void SVC_Handler(void)
{
}*/

void DebugMon_Handler(void)
{
}

/*void PendSV_Handler(void)
{
}*/

/* SysTick 现在是 FreeRTOS 的心跳，交给 port.c 的 xPortSysTickHandler() 处理。
   调度器还没启动时不能调它（那时内核的数据结构还没初始化好）。 */
extern void xPortSysTickHandler(void);
void SysTick_Handler(void)
{
#if (INCLUDE_xTaskGetSchedulerState == 1)
  if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
  {
#endif
    xPortSysTickHandler();
#if (INCLUDE_xTaskGetSchedulerState == 1)
  }
#endif
}
