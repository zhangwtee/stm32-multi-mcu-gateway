#include "stm32f4xx.h"
#include "Delay.h"
#include "GatewayCfg.h"
#include "Sensor.h"

/* 光敏 PA0：ADC1 单通道连续转换 + DMA2 循环搬运，结果一直在 s_adc 里 */
static volatile uint16_t s_adc;

void Sensor_Init(void)
{
	GPIO_InitTypeDef gpio;
	DMA_InitTypeDef dma;
	ADC_CommonInitTypeDef common;
	ADC_InitTypeDef adc;

	RCC_AHB1PeriphClockCmd(RCC_AHB1Periph_GPIOA | RCC_AHB1Periph_DMA2, ENABLE);
	RCC_APB2PeriphClockCmd(RCC_APB2Periph_ADC1, ENABLE);

	gpio.GPIO_Pin = LIGHT_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AN;
	gpio.GPIO_PuPd = GPIO_PuPd_NOPULL;
	GPIO_Init(GPIOA, &gpio);

	DMA_DeInit(DMA2_Stream0);
	dma.DMA_Channel = DMA_Channel_0;
	dma.DMA_PeripheralBaseAddr = (uint32_t)&ADC1->DR;
	dma.DMA_Memory0BaseAddr = (uint32_t)&s_adc;
	dma.DMA_DIR = DMA_DIR_PeripheralToMemory;
	dma.DMA_BufferSize = 1;
	dma.DMA_PeripheralInc = DMA_PeripheralInc_Disable;
	dma.DMA_MemoryInc = DMA_MemoryInc_Disable;
	dma.DMA_PeripheralDataSize = DMA_PeripheralDataSize_HalfWord;
	dma.DMA_MemoryDataSize = DMA_MemoryDataSize_HalfWord;
	dma.DMA_Mode = DMA_Mode_Circular;
	dma.DMA_Priority = DMA_Priority_High;
	dma.DMA_FIFOMode = DMA_FIFOMode_Disable;
	dma.DMA_FIFOThreshold = DMA_FIFOThreshold_HalfFull;
	dma.DMA_MemoryBurst = DMA_MemoryBurst_Single;
	dma.DMA_PeripheralBurst = DMA_PeripheralBurst_Single;
	DMA_Init(DMA2_Stream0, &dma);
	DMA_Cmd(DMA2_Stream0, ENABLE);

	ADC_CommonStructInit(&common);
	common.ADC_Mode = ADC_Mode_Independent;
	common.ADC_Prescaler = ADC_Prescaler_Div4;		/* 84MHz/4 = 21MHz */
	common.ADC_DMAAccessMode = ADC_DMAAccessMode_Disabled;
	common.ADC_TwoSamplingDelay = ADC_TwoSamplingDelay_5Cycles;
	ADC_CommonInit(&common);

	ADC_StructInit(&adc);
	adc.ADC_Resolution = ADC_Resolution_12b;
	adc.ADC_ScanConvMode = DISABLE;
	adc.ADC_ContinuousConvMode = ENABLE;
	adc.ADC_ExternalTrigConvEdge = ADC_ExternalTrigConvEdge_None;
	adc.ADC_DataAlign = ADC_DataAlign_Right;
	adc.ADC_NbrOfConversion = 1;
	ADC_Init(ADC1, &adc);

	ADC_RegularChannelConfig(ADC1, LIGHT_CH, 1, ADC_SampleTime_480Cycles);
	ADC_DMARequestAfterLastTransferCmd(ADC1, ENABLE);
	ADC_DMACmd(ADC1, ENABLE);
	ADC_Cmd(ADC1, ENABLE);
	Delay_us(10);		/* 等 ADC 上电稳定 */
	ADC_SoftwareStartConv(ADC1);
}

uint16_t Light_Raw(void)
{
	return s_adc;
}

uint8_t Light_Read(void)
{
	uint32_t v = s_adc;

	if (LIGHT_INVERT)
	{
		v = 4095 - v;
	}
	return (uint8_t)(v * 100 / 4095);
}
