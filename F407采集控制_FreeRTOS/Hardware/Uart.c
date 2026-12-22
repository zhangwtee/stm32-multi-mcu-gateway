#include "stm32f4xx.h"
#include "GatewayCfg.h"
#include "Uart.h"

/* USART1 PA9=TX / PA10=RX，接收中断进 64 字节环形缓冲，由协议层轮询取走 */
#define RX_SIZE 64

static volatile uint8_t s_rx[RX_SIZE];
static volatile uint8_t s_head;
static volatile uint8_t s_tail;

void Uart_Init(void)
{
	GPIO_InitTypeDef gpio;
	USART_InitTypeDef usart;
	NVIC_InitTypeDef nvic;

	RCC_AHB1PeriphClockCmd(UART_RCC, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_USART1, ENABLE);

	GPIO_PinAFConfig(UART_PORT, UART_TX_SRC, UART_AF);
	GPIO_PinAFConfig(UART_PORT, UART_RX_SRC, UART_AF);

	gpio.GPIO_Pin = UART_TX_PIN | UART_RX_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AF;
	gpio.GPIO_OType = GPIO_OType_PP;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(UART_PORT, &gpio);

	USART_StructInit(&usart);
	usart.USART_BaudRate = UART_BAUD;
	usart.USART_WordLength = USART_WordLength_8b;
	usart.USART_StopBits = USART_StopBits_1;
	usart.USART_Parity = USART_Parity_No;
	usart.USART_HardwareFlowControl = USART_HardwareFlowControl_None;
	usart.USART_Mode = USART_Mode_Rx | USART_Mode_Tx;
	USART_Init(USART1, &usart);

	USART_ITConfig(USART1, USART_IT_RXNE, ENABLE);

	NVIC_PriorityGroupConfig(NVIC_PriorityGroup_4);
	nvic.NVIC_IRQChannel = USART1_IRQn;
	nvic.NVIC_IRQChannelPreemptionPriority = 6;
	nvic.NVIC_IRQChannelSubPriority = 0;
	nvic.NVIC_IRQChannelCmd = ENABLE;
	NVIC_Init(&nvic);

	USART_Cmd(USART1, ENABLE);
}

void Uart_Send(const char *s)
{
	while (*s)
	{
		while (USART_GetFlagStatus(USART1, USART_FLAG_TXE) == RESET);
		USART_SendData(USART1, (uint8_t)*s++);
	}
}

uint8_t Uart_Get(uint8_t *b)
{
	if (s_head == s_tail)
	{
		return 0;
	}
	*b = s_rx[s_tail];
	s_tail = (uint8_t)((s_tail + 1) % RX_SIZE);
	return 1;
}

void USART1_IRQHandler(void)
{
	if (USART_GetITStatus(USART1, USART_IT_RXNE) != RESET)
	{
		uint8_t d = (uint8_t)USART_ReceiveData(USART1);
		uint8_t next = (uint8_t)((s_head + 1) % RX_SIZE);
		if (next != s_tail)
		{
			s_rx[s_head] = d;
			s_head = next;
		}
	}
}
