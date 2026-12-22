/* app_f407.c —— 模拟器桩：界面调用静音/在线状态时不做串口发送 */
#include "app_f407.h"

void app_f407_mute(int on)
{
    (void)on;
}

bool app_f407_online(void)
{
    return true;
}
