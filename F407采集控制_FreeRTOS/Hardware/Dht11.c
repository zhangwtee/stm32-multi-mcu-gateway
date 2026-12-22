#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include "Delay.h"
#include "GatewayCfg.h"
#include "Dht11.h"

/* DHT11 单总线：PA4 开漏输出 + 上拉，主机拉低 20ms 发起始信号，
 * 然后释放总线，用 DWT 延时收 40 位（高电平 26~28us=0，70us=1）。
 * 关中断只包住单次电平等待和采样（约 100~160us），位与位之间放开，
 * 9600 波特率一个字节约 1ms，串口收中断能及时进，不丢字节。 */

static uint8_t WaitLevel(uint8_t level, uint16_t us)
{
	while (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN) != level)
	{
		if (--us == 0)
		{
			return 1;       /* 超时 */
		}
		Delay_us(1);
	}
	return 0;
}

void Dht_Init(void)
{
	GPIO_InitTypeDef gpio;

	RCC_AHB1PeriphClockCmd(DHT_RCC, ENABLE);

	gpio.GPIO_Pin = DHT_PIN;
	gpio.GPIO_Mode = GPIO_Mode_OUT;
	gpio.GPIO_OType = GPIO_OType_OD;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(DHT_PORT, &gpio);

	GPIO_SetBits(DHT_PORT, DHT_PIN);
}

uint8_t Dht_Read(uint8_t *humi, int16_t *temp10)
{
	uint8_t data[5] = { 0, 0, 0, 0, 0 };
	uint8_t i, ok = 1;

	/* 起始信号：拉低 20ms 后释放 */
	GPIO_ResetBits(DHT_PORT, DHT_PIN);
	Delay_ms(20);
	GPIO_SetBits(DHT_PORT, DHT_PIN);

	taskENTER_CRITICAL();

	if (WaitLevel(0, 100)) { ok = 0; }          /* 传感器拉低应答 80us */
	else if (WaitLevel(1, 100)) { ok = 0; }     /* 应答低电平结束 */
	else if (WaitLevel(0, 100)) { ok = 0; }     /* 应答高电平结束 */

	taskEXIT_CRITICAL();

	for (i = 0; ok && i < 40; i++)
	{
		uint8_t bit = 0;
		taskENTER_CRITICAL();
		if (WaitLevel(1, 100)) { ok = 0; }      /* 每位先低 50us，等上升沿 */
		else
		{
			Delay_us(40);                       /* 40us 后仍为高 = 1 */
			if (GPIO_ReadInputDataBit(DHT_PORT, DHT_PIN)) { bit = 1; }
			if (WaitLevel(0, 100)) { ok = 0; }  /* 等这一位高电平结束 */
		}
		taskEXIT_CRITICAL();

		data[i >> 3] = (uint8_t)((data[i >> 3] << 1) | bit);
	}

	if (!ok)
	{
		return 0;
	}
	if ((uint8_t)(data[0] + data[1] + data[2] + data[3]) != data[4])
	{
		return 0;
	}

	*humi = data[0];
	*temp10 = (int16_t)data[2] * 10 + ((data[3] <= 9) ? data[3] : 0);
	return 1;
}
