#include "stm32f4xx.h"
#include "FreeRTOS.h"
#include "task.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "GatewayCfg.h"
#include "Uart.h"
#include "Proto.h"

/* 帧格式：$内容*，内容为 ASCII 文本。协议见 环境网关/通信协议_F407_F103.md */

volatile uint8_t g_link;
volatile uint8_t g_mute;
volatile int16_t g_alarmTemp10;

static char s_buf[64];
static uint8_t s_len;
static uint8_t s_in;            /* 1=已收到 $，正在收内容 */
static TickType_t s_helloTick;

static void Proto_Handle(char *s)
{
	if (strcmp(s, "HELLO") == 0)
	{
		s_helloTick = xTaskGetTickCount();
		g_link = 1;
		Uart_Send("$ACK*\r\n");
	}
	else if (strncmp(s, "MUTE,", 5) == 0)
	{
		g_mute = (atoi(s + 5) != 0) ? 1 : 0;
	}
}

void Proto_Poll(void)
{
	uint8_t c;

	while (Uart_Get(&c))
	{
		if (c == '$')
		{
			s_in = 1;
			s_len = 0;
		}
		else if (c == '*' && s_in)
		{
			s_buf[s_len] = '\0';
			s_in = 0;
			Proto_Handle(s_buf);
		}
		else if (s_in)
		{
			if (s_len < sizeof(s_buf) - 1)
			{
				s_buf[s_len++] = (char)c;
			}
			else
			{
				s_in = 0;		/* 超长帧丢弃 */
			}
		}
	}

	if (g_link && (xTaskGetTickCount() - s_helloTick) > pdMS_TO_TICKS(LINK_TIMEOUT_MS))
	{
		g_link = 0;
	}
}

void Proto_SendEnv(uint8_t light, int16_t temp10, int16_t tilt,
                   uint8_t buzz, uint8_t humi, uint8_t dhtTemp)
{
	char buf[72];

	if (!g_link)
	{
		return;
	}
	snprintf(buf, sizeof(buf), "$ENV,%u,%d,%d,%u,%u,%u,%u*\r\n",
	         light, temp10, tilt, buzz, g_mute, humi, dhtTemp);
	Uart_Send(buf);
}
