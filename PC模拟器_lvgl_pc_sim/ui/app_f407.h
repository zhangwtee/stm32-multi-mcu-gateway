#ifndef APP_F407_H
#define APP_F407_H

#include <stdbool.h>

/* 模拟器桩：F407 串口协议在板子上由 app_f407.c 实现，这里只保留界面用到的接口 */
void app_f407_mute(int on);
bool app_f407_online(void);

#endif
