#ifndef DATA_LOG_H
#define DATA_LOG_H

#include <stdbool.h>

/* 24 小时温湿度记录：24 个整点采样，环形覆盖。
 * 板子上从 SD 卡读取/追加，模拟器里用 data_log_sim_fill 造数据。
 * 每点两路数据：天气（S3 联网）和本地（F407 DHT11）。
 */

#define LOG_HOURS 24

typedef struct {
    float temp;      /* 天气温度 ℃ */
    int humi;        /* 天气湿度 % */
    float loc_temp;  /* 本地 DHT11 温度 ℃ */
    int loc_humi;    /* 本地 DHT11 湿度 % */
    bool loc_ok;     /* 本地数据是否有效（F407 离线或 DHT11 失败为 false） */
} log_point_t;

/* 当前有效记录数，0 表示没有真实历史数据 */
int data_log_count(void);

/* 取第 i 个小时的数据（0=24小时前，23=最近），越界返回最近值 */
log_point_t data_log_get(int i);

/* 今日（最近 LOG_HOURS 个点）最高/最低，温度保留 1 位小数（按天气数据统计） */
void data_log_today(float *t_hi, float *t_lo, int *h_hi, int *h_lo);

/* 追加一个采样点（板子上写 SD 卡时调用） */
void data_log_push(float temp, int humi, float loc_temp, int loc_humi, bool loc_ok);

#ifdef SIMULATOR
/* 造 24 小时演示数据：温度按正弦日变化，湿度反相 */
void data_log_sim_fill(void);
#endif

#endif
