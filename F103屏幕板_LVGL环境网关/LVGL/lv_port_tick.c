#include "stm32f10x.h"
#include "lvgl.h"
#include "lv_port_tick.h"

/* TIM6 1ms 中断：72MHz / 72 = 1MHz, /1000 = 1kHz */
void lv_port_tick_init(void)
{
    TIM_TimeBaseInitTypeDef tim;
    NVIC_InitTypeDef nvic;

    RCC_APB1PeriphClockCmd(RCC_APB1Periph_TIM6, ENABLE);

    TIM_TimeBaseStructInit(&tim);
    tim.TIM_Prescaler = 72 - 1;
    tim.TIM_Period = 1000 - 1;
    TIM_TimeBaseInit(TIM6, &tim);

    TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
    TIM_ITConfig(TIM6, TIM_IT_Update, ENABLE);
    TIM_Cmd(TIM6, ENABLE);

    nvic.NVIC_IRQChannel = TIM6_IRQn;
    nvic.NVIC_IRQChannelPreemptionPriority = 1;
    nvic.NVIC_IRQChannelSubPriority = 1;
    nvic.NVIC_IRQChannelCmd = ENABLE;
    NVIC_Init(&nvic);
}

void TIM6_IRQHandler(void)
{
    if(TIM_GetITStatus(TIM6, TIM_IT_Update) != RESET) {
        TIM_ClearITPendingBit(TIM6, TIM_IT_Update);
        lv_tick_inc(1);
    }
}
