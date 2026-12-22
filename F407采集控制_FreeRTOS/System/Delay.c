#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"

/*
 * 这份工程自带的 core_cm3.h 是 SPL 里那版老 CMSIS，只有 CoreDebug，
 * 没有 DWT 结构体（DWT 是 CMSIS 4.x 才补进来的），所以直接按地址访问。
 * 地址取自 Cortex-M4 技术手册：DWT 控制寄存器 0xE0001000，周期计数器 0xE0001004。
 * DWT_CTRL 的 bit0 是 CYCCNTENA。
 */
#define DWT_CTRL            ( *( volatile uint32_t * ) 0xE0001000 )
#define DWT_CYCCNT          ( *( volatile uint32_t * ) 0xE0001004 )
#define DWT_CTRL_CYCCNTENA  ( 1UL << 0 )

/**
  * @brief  延时初始化
  * @param  无
  * @retval 无
  *
  * 打开 Cortex-M4 内核自带的 DWT 周期计数器（Data Watchpoint and Trace）。
  *
  * 为什么不用 SysTick：SysTick 现在被 FreeRTOS 当成系统心跳了，
  * 原来那版 Delay_us 直接往 SysTick->LOAD / VAL / CTRL 里写，
  * 一调用就把心跳周期改掉、最后还把 ENABLE 位清零 —— 整个系统就死在那儿了。
  * DWT 是另一套独立的硬件计数器，只读它，跟 FreeRTOS 永不冲突，
  * 而且调度器启动前、中断服务函数里都能用。
  *
  * 必须在用 Delay_us 之前调用一次，否则 CYCCNT 不动，Delay_us 会死循环。
  */
void Delay_Init(void)
{
	CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;		//使能跟踪调试模块
	DWT_CYCCNT = 0;										//计数器清零
	DWT_CTRL |= DWT_CTRL_CYCCNTENA;						//启动周期计数器
}

/**
  * @brief  微秒级延时
  * @param  xus 延时时长
  * @retval 无
  */
void Delay_us(uint32_t xus)
{
	uint32_t start = DWT_CYCCNT;
	uint32_t ticks = xus * (SystemCoreClock / 1000000);	//1us 等于多少个 CPU 周期

	//CYCCNT 是 32 位只增不减的计数器，减法会自动处理回绕
	while ((DWT_CYCCNT - start) < ticks);
}

/**
  * @brief  毫秒级延时
  * @param  xms 延时时长，范围：0~4294967295
  * @retval 无
  *
  * 关键在分支：调度器跑起来以后要调 vTaskDelay 把 CPU 让出去，
  * 而不是占着 CPU 空转 —— 否则低优先级的任务永远得不到执行。
  */
void Delay_ms(uint32_t xms)
{
	if (xTaskGetSchedulerState() != taskSCHEDULER_NOT_STARTED)
	{
		//调度器已经在跑了：让出 CPU，别的任务能在这段时间干活
		vTaskDelay(pdMS_TO_TICKS(xms));
	}
	else
	{
		//调度器还没启动（或已经停了）：这时候调 vTaskDelay 会崩，只能死等
		while (xms--)
		{
			Delay_us(1000);
		}
	}
}

/**
  * @brief  毫秒级延时，但绝不让出 CPU
  * @param  xms 延时时长，范围：0~4294967295
  * @retval 无
  *
  * 和 Delay_ms 只差一点：它不看调度器状态，永远忙等。
  *
  * 什么时候必须用它 —— 这些场合调 Delay_ms 会出事：
  *   - 中断服务函数里
  *   - taskENTER_CRITICAL() 保护的临界区里
  * 这两种地方任务切换是被关掉的，调 vTaskDelay 会卡死或触发断言。
  *
  * 它只读 DWT、不碰任何 FreeRTOS API，所以上面两种场合都安全。
  * 代价是这段时间 CPU 被完全占着 —— 别拿它当常规延时用。
  */
void Delay_xms(uint32_t xms)
{
	while (xms--)
	{
		Delay_us(1000);
	}
}

/**
  * @brief  秒级延时
  * @param  xs 延时时长，范围：0~4294967295
  * @retval 无
  */
void Delay_s(uint32_t xs)
{
	while (xs--)
	{
		Delay_ms(1000);
	}
}
