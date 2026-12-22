#ifndef UI_HOME_H
#define UI_HOME_H

#include <stdbool.h>

void ui_home_create(void);

/* 数据入口：串口收到 F407/ESP32 数据后调用对应函数刷新界面 */
void ui_home_set_time(int hour, int min, int sec);
void ui_home_set_date(int mon, int day, int week);  /* week: 1=一 ... 7=日 */
void ui_home_set_weather(const char *text, int hi, int lo);
void ui_home_set_city(const char *city, int temp);
void ui_home_set_sun(int rise_h, int rise_m, int set_h, int set_m);
void ui_home_set_aqi(int aqi);
void ui_home_set_sensor(float temp, int humi, int light);
void ui_home_clear_sensor(void);   /* F407 离线时只清底部温/湿/光三格 */
void ui_home_set_light(int light); /* DHT11 无效时只刷新光照 */
void ui_home_set_wifi(bool on);
void ui_home_set_mute(int on);     /* 报警静音按钮状态：0=静音(响铃)，1=已静音 */
void ui_home_set_f407(bool on);    /* F407 链路状态：离线时静音按钮变灰且不可点 */
/* 链路状态：false 时所有数据位显示 --，避免未握手就露出假数据 */
void ui_home_set_link(bool on);

#ifdef SIMULATOR
void ui_home_sim_start(void);
#endif

#endif
