#ifndef SD_LOG_H
#define SD_LOG_H

#include <stdbool.h>
#include "data_log.h"

/* SD 卡历史记录：CSV 文件 0:HISTORY.CSV，每行
 * YYYY-MM-DD HH:00,天气温度,天气湿度,本地温度10,本地湿度
 * 时间为 S3 的 $TIME；天气温湿度来自 S3 的 $WEATHER；本地温度单位 0.1℃、湿度 % 来自 F407 的 $ENV。
 * 本地无效时写 -9999,255；旧格式只有前三列，读到时本地字段按无效处理。
 */
bool sd_log_init(void);
bool sd_log_ready(void);
bool sd_log_write(int year, int mon, int day, int hour, float temp, int humi,
                  float loc_temp, int loc_humi, bool loc_ok);
/* 读取最近 max 条，按时间先后写入 out，返回实际条数 */
int  sd_log_read_last(log_point_t *out, int max);
/* 最后一条记录的整点 key：(月*32+日)*24+时；无记录或未挂载返回 -1。
 * app_uart 用它初始化已记录小时，避免重启/重连后同一整点重复写。 */
int  sd_log_last_key(void);

#endif
