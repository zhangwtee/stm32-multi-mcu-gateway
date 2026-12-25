#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "GatewayCfg.h"
#include "Encoder.h"

/* 旋转编码器模块（KEY/S1/S2）：S1(A)=PE1，S2(B)=PE2，两相下降沿中断，读另一相电平判方向 */
volatile int16_t g_encCount;

void Enc_Init(void)
{
	GPIO_InitTypeDef gpio;
	EXTI_InitTypeDef exti;
	NVIC_InitTypeDef nvic;

	RCC_AHB1PeriphClockCmd(ENC_RCC, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_SYSCFG, ENABLE);

	gpio.GPIO_Pin = ENC_A_PIN | ENC_B_PIN;
	gpio.GPIO_Mode = GPIO_Mode_IN;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	GPIO_Init(ENC_PORT, &gpio);

	SYSCFG_EXTILineConfig(EXTI_PortSourceGPIOE, ENC_A_SRC);
	SYSCFG_EXTILineConfig(EXTI_PortSourceGPIOE, ENC_B_SRC);

	exti.EXTI_Line = EXTI_Line1 | EXTI_Line2;
	exti.EXTI_Mode = EXTI_Mode_Interrupt;
	exti.EXTI_Trigger = EXTI_Trigger_Falling;
	exti.EXTI_LineCmd = ENABLE;
	EXTI_Init(&exti);

	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);
	nvic.NVIC_IRQChannel = EXTI1_IRQn;
	nvic.NVIC_IRQChannelPreemptionPriority = 6;
	nvic.NVIC_IRQChannelSubPriority = 0;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic);

	nvic.NVIC_IRQChannel = EXTI2_IRQn;
	nvic.NVIC_IRQChannelPreemptionPriority = 6;
	nvic.NVIC_IRQChannelSubPriority = 0;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic);
}

int16_t Enc_Get(void)
{
	int16_t t;
	taskENTER_CRITICAL();
	t = g_encCount;
	g_encCount = 0;
	taskEXIT_CRITICAL();
	return t;
}

void EXTI1_IRQHandler(void)
{
	if (EXTI_GetITStatus(EXTI_Line1) != RESET)
	{
		if (GPIO_ReadInputDataBit(ENC_PORT, ENC_A_PIN) == 0)
		{
			if (GPIO_ReadInputDataBit(ENC_PORT, ENC_B_PIN) == 0)
			{
				g_encCount--;
			}
		}
		EXTI_ClearITPendingBit(EXTI_Line1);
	}
}

void EXTI2_IRQHandler(void)
{
	if (EXTI_GetITStatus(EXTI_Line2) != RESET)
	{
		if (GPIO_ReadInputDataBit(ENC_PORT, ENC_B_PIN) == 0)
		{
			if (GPIO_ReadInputDataBit(ENC_PORT, ENC_A_PIN) == 0)
			{
				g_encCount++;
			}
		}
		EXTI_ClearITPendingBit(EXTI_Line2);
	}
}
