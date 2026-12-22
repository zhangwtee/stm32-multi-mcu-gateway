#ifndef UI_FORECAST_H
#define UI_FORECAST_H

#include <stdbool.h>

/* 未来 4 天预报：天气码 + 高低温，来自 S3 的 $FORECAST 帧 */
typedef struct {
    int code;
    int high;
    int low;
} forecast_day_t;

/* 串口收到帧后填入，未收到时 received=false，页面显示 -- */
extern forecast_day_t g_forecast[4];
extern bool g_forecast_received;

void ui_forecast_create(void);
void ui_forecast_set_week(int week);  /* 今天星期 1=一..7=日，推算预报"周X" */
void ui_forecast_refresh(void);
void ui_forecast_show(void);
void ui_forecast_hide(void);

#endif
