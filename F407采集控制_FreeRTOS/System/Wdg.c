#include "stm32f4xx.h"
#include "GatewayCfg.h"
#include "Wdg.h"

/* 独立看门狗：LSI 32kHz / 64 = 500Hz，重装值 WDG_RELOAD 决定超时 */
void Wdg_Init(void)
{
#if WDG_ENABLE
	IWDG_WriteAccessCmd(IWDG_WriteAccess_Enable);
	IWDG_SetPrescaler(IWDG_Prescaler_64);
	IWDG_SetReload(WDG_RELOAD);
	IWDG_ReloadCounter();
	IWDG_Enable();
#endif
}

void Wdg_Feed(void)
{
#if WDG_ENABLE
	IWDG_ReloadCounter();
#endif
}
