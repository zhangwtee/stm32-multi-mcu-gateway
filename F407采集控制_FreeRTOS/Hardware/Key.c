#include "stm32f4xx.h"
#include "GatewayCfg.h"
#include "Key.h"

/* KY-040 编码器自带的按键 SW：PE0 上拉输入，按下接地。扫描周期按 20ms 设计 */
static uint8_t s_stable;    /* 消抖后的状态：1=按下 */
static uint8_t s_cnt;
static uint16_t s_hold;     /* 按住时长，单位 20ms */
static uint8_t s_long;      /* 本次按下已报过长按 */

void Key_Init(void)
{
	GPIO_InitTypeDef gpio;

	RCC_AHB1PeriphClockCmd(KEY_RCC, ENABLE);

	gpio.GPIO_Pin = KEY_PIN;
	gpio.GPIO_Mode = GPIO_Mode_IN;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	GPIO_Init(KEY_PORT, &gpio);
}

uint8_t Key_Scan(void)
{
	uint8_t raw = (GPIO_ReadInputDataBit(KEY_PORT, KEY_PIN) == 0) ? 1 : 0;

	if (raw != s_stable)
	{
		if (++s_cnt >= 3)
		{
			s_cnt = 0;
			s_stable = raw;
			if (s_stable)
			{
				s_hold = 0;
				s_long = 0;
			}
			else if (!s_long)
			{
				return 1;		/* 松开且没报过长按 -> 短按 */
			}
		}
	}
	else
	{
		s_cnt = 0;
		if (s_stable)
		{
			if (s_hold < 1000) { s_hold++; }
			if (!s_long && s_hold >= 50)
			{
				s_long = 1;
				return 2;		/* 按住 50*20ms = 1s -> 长按 */
			}
		}
	}
	return 0;
}
