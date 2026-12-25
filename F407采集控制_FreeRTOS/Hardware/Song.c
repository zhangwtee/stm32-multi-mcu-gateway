#include "stm32f4xx.h"
#include "Delay.h"
#include "GatewayCfg.h"
#include "Song.h"

/* 无源蜂鸣器：PA8(TIM1_CH1)；实物为外接蜂鸣器接 PA8（原理图原设计经 Q1 驱动 BUZZER1）；PWM 50%，频率 = 1MHz/(ARR+1) */
#define NOTE_NUM 9

static const uint16_t s_noteHz[NOTE_NUM] = {
	0, 262, 294, 330, 349, 392, 440, 494, 523
};	/* 0=休止, 1=C4 2=D4 3=E4 4=F4 5=G4 6=A4 7=B4 8=C5 */

typedef struct
{
	uint8_t note;
	uint8_t beat;
} Note;

/* 小星星：1 1 5 5 6 6 5- / 4 4 3 3 2 2 1- / 5 5 4 4 3 3 2- / 5 5 4 4 3 3 2- / 1 1 5 5 6 6 5- / 4 4 3 3 2 2 1- */
static const Note s_twinkle[] = {
	{1,1},{1,1},{5,1},{5,1},{6,1},{6,1},{5,2},
	{4,1},{4,1},{3,1},{3,1},{2,1},{2,1},{1,2},
	{5,1},{5,1},{4,1},{4,1},{3,1},{3,1},{2,2},
	{5,1},{5,1},{4,1},{4,1},{3,1},{3,1},{2,2},
	{1,1},{1,1},{5,1},{5,1},{6,1},{6,1},{5,2},
	{4,1},{4,1},{3,1},{3,1},{2,1},{2,1},{1,2}
};

volatile uint8_t g_songIdx;
volatile uint8_t g_songNote;

void Song_Tone(uint16_t hz)
{
	uint32_t arr;

	if (hz == 0)
	{
		TIM_SetCompare1(SONG_TIM, 0);		/* 占空比 0 = 不响 */
		return;
	}
	arr = 1000000UL / hz - 1;
	TIM_SetAutoreload(SONG_TIM, arr);
	TIM_SetCompare1(SONG_TIM, (uint16_t)((arr + 1) / 2));	/* 50% 占空比 */
}

void Song_Init(void)
{
	GPIO_InitTypeDef gpio;
	TIM_TimeBaseInitTypeDef tim;
	TIM_OCInitTypeDef oc;

	RCC_AHB1PeriphClockCmd(SONG_RCC, ENABLE);
	RCC_APB2PeriphClockCmd(SONG_TIM_RCC, ENABLE);	/* TIM1 在 APB2 */

	GPIO_PinAFConfig(SONG_PORT, SONG_PIN_SRC, SONG_AF);
	gpio.GPIO_Pin = SONG_PIN;
	gpio.GPIO_Mode = GPIO_Mode_AF;
	gpio.GPIO_OType = GPIO_OType_PP;
	gpio.GPIO_PuPd = GPIO_PuPd_UP;
	gpio.GPIO_Speed = GPIO_Speed_50MHz;
	GPIO_Init(SONG_PORT, &gpio);

	TIM_TimeBaseStructInit(&tim);
	tim.TIM_Prescaler = SONG_PSC;
	tim.TIM_Period = 1000 - 1;
	tim.TIM_CounterMode = TIM_CounterMode_Up;
	tim.TIM_ClockDivision = TIM_CKD_DIV1;
	TIM_TimeBaseInit(SONG_TIM, &tim);

	TIM_OCStructInit(&oc);
	oc.TIM_OCMode = TIM_OCMode_PWM1;
	oc.TIM_OutputState = TIM_OutputState_Enable;
	oc.TIM_Pulse = 0;
	oc.TIM_OCPolarity = TIM_OCPolarity_High;
	TIM_OC1Init(SONG_TIM, &oc);
	TIM_OC1PreloadConfig(SONG_TIM, TIM_OCPreload_Enable);
	TIM_ARRPreloadConfig(SONG_TIM, ENABLE);
	TIM_CtrlPWMOutputs(SONG_TIM, ENABLE);		/* 高级定时器 TIM1 必须开 MOE 才有输出 */
	TIM_Cmd(SONG_TIM, ENABLE);
}

void Song_Play(uint8_t id)
{
	const Note *p;
	uint16_t n, i;

	if (id == 0)
	{
		p = s_twinkle;
		n = sizeof(s_twinkle) / sizeof(s_twinkle[0]);
	}
	else
	{
		return;
	}

	for (i = 0; i < n; i++)
	{
		g_songIdx = (uint8_t)i;
		g_songNote = p[i].note;
		Song_Tone(s_noteHz[p[i].note]);
		Delay_ms((uint32_t)p[i].beat * SONG_BEAT_MS);
		Song_Tone(0);
		Delay_ms(30);
	}
	g_songNote = 0;
}
