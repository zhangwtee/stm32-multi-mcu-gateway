#include "stm32f4xx.h"
#include "Delay.h"
#include "GatewayCfg.h"

/* MPU6050 软件 I2C：PC0=SCL，PC1=SDA，开漏输出，半周期延时 10us */

static void SI2C_SCL(uint8_t v)
{
	GPIO_WriteBit(MPU_SCL_PORT, MPU_SCL_PIN, (BitAction)v);
	Delay_us(10);
}

static void SI2C_SDA(uint8_t v)
{
	GPIO_WriteBit(MPU_SDA_PORT, MPU_SDA_PIN, (BitAction)v);
	Delay_us(10);
}

static uint8_t SI2C_ReadSDA(void)
{
	uint8_t v;
	v = GPIO_ReadInputDataBit(MPU_SDA_PORT, MPU_SDA_PIN);
	Delay_us(10);
	return v;
}

void SI2C_Init(void)
{
	GPIO_InitTypeDef gpio;

	RCC_AHB1PeriphClockCmd(MPU_I2C_RCC, ENABLE);

	gpio.GPIO_Pin = MPU_SCL_PIN | MPU_SDA_PIN;
	gpio.GPIO_Mode = GPIO_Mode_OUT;
	gpio.GPIO_OType = GPIO_OType_OD;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(MPU_SCL_PORT, &gpio);

	GPIO_SetBits(MPU_SCL_PORT, MPU_SCL_PIN);
	GPIO_SetBits(MPU_SDA_PORT, MPU_SDA_PIN);
}

void SI2C_Start(void)
{
	SI2C_SDA(1);
	SI2C_SCL(1);
	SI2C_SDA(0);
	SI2C_SCL(0);
}

void SI2C_Stop(void)
{
	SI2C_SDA(0);
	SI2C_SCL(1);
	SI2C_SDA(1);
}

void SI2C_Send(uint8_t Byte)
{
	uint8_t i;
	for (i = 0; i < 8; i++)
	{
		SI2C_SDA(!!(Byte & (0x80 >> i)));
		SI2C_SCL(1);
		SI2C_SCL(0);
	}
}

uint8_t SI2C_Recv(void)
{
	uint8_t i, Byte = 0x00;
	SI2C_SDA(1);
	for (i = 0; i < 8; i++)
	{
		SI2C_SCL(1);
		if (SI2C_ReadSDA()) { Byte |= (0x80 >> i); }
		SI2C_SCL(0);
	}
	return Byte;
}

void SI2C_SendAck(uint8_t AckBit)
{
	SI2C_SDA(AckBit);
	SI2C_SCL(1);
	SI2C_SCL(0);
}

uint8_t SI2C_RecvAck(void)
{
	uint8_t AckBit;
	SI2C_SDA(1);
	SI2C_SCL(1);
	AckBit = SI2C_ReadSDA();
	SI2C_SCL(0);
	return AckBit;
}
