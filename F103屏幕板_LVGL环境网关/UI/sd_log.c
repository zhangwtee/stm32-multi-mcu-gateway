/* sd_log.c —— SD 卡上的温湿度历史文件
 * 写：整点追加一行；读：顺序扫描，环形保留最近 24 条。
 * 没插卡 / 未挂载时所有函数安全返回，界面继续用 RAM 缓冲显示。
 */
#include <stdio.h>
#include "ff.h"
#include "sdio_sdcard.h"
#include "sd_log.h"

#define LOG_PATH  "0:HISTORY.CSV"

static FATFS s_fs;
static bool s_ready = false;

bool sd_log_init(void)
{
    if (SD_Init() != SD_OK) return false;
    if (f_mount(&s_fs, "0:", 1) != FR_OK) return false;
    s_ready = true;
    return true;
}

bool sd_log_ready(void)
{
    return s_ready;
}

bool sd_log_write(int year, int mon, int day, int hour, float temp, int humi,
                  float loc_temp, int loc_humi, bool loc_ok)
{
    FIL f;
    FRESULT fr;
    bool ok = false;
    int lt10 = -9999;

    if (loc_ok) {
        lt10 = (int)(loc_temp * 10.0f + (loc_temp >= 0 ? 0.5f : -0.5f));
        if (lt10 < -400) lt10 = -400;
        if (lt10 > 800) lt10 = 800;
    }
    if (!s_ready) return false;
    fr = f_open(&f, LOG_PATH, FA_WRITE | FA_OPEN_ALWAYS);
    if (fr != FR_OK) return false;
    if (f_lseek(&f, f_size(&f)) == FR_OK) {
        f_printf(&f, "%04d-%02d-%02d %02d:00,%d,%d,%d,%d\n",
                 year, mon, day, hour, (int)temp, humi,
                 lt10, loc_ok ? loc_humi : 255);
        ok = true;
    }
    f_close(&f);
    return ok;
}

/* 解析一行 CSV：新格式 5 列、旧格式 3 列都认；p 可为 NULL，key 可为 NULL */
static bool parse_line(const char *line, log_point_t *p, int *key)
{
    int mon, day, hour, temp, humi, lt10 = -9999, lhumi = 255;
    if (sscanf(line, "%*d-%d-%d %d:00,%d,%d,%d,%d",
               &mon, &day, &hour, &temp, &humi, &lt10, &lhumi) != 7) {
        /* 旧格式只有天气两列：本地字段按无效处理 */
        lt10 = -9999;
        lhumi = 255;
        if (sscanf(line, "%*d-%d-%d %d:00,%d,%d",
                   &mon, &day, &hour, &temp, &humi) != 5) return false;
    }
    if (p) {
        p->temp = (float)temp;
        p->humi = humi;
        p->loc_ok = (lt10 >= -400 && lt10 <= 800 && lhumi <= 100);
        p->loc_temp = p->loc_ok ? (float)lt10 / 10.0f : 0.0f;
        p->loc_humi = p->loc_ok ? lhumi : 0;
    }
    if (key) *key = (mon * 32 + day) * 24 + hour;
    return true;
}

int sd_log_read_last(log_point_t *out, int max)
{
    FIL f;
    TCHAR line[64];
    log_point_t ring[LOG_HOURS];
    int total = 0;
    int n;

    if (!s_ready || !out || max <= 0) return 0;
    if (max > LOG_HOURS) max = LOG_HOURS;
    if (f_open(&f, LOG_PATH, FA_READ) != FR_OK) return 0;

    while (f_gets(line, sizeof(line), &f) != NULL) {
        log_point_t p;
        if (!parse_line((const char *)line, &p, NULL)) continue;
        ring[total % LOG_HOURS] = p;
        total++;
    }
    f_close(&f);

    n = (total < max) ? total : max;
    for (int i = 0; i < n; i++) {
        int idx = (total - n + i) % LOG_HOURS;
        out[i] = ring[idx];
    }
    return n;
}

int sd_log_last_key(void)
{
    FIL f;
    TCHAR line[64];
    int key = -1, k;

    if (!s_ready) return -1;
    if (f_open(&f, LOG_PATH, FA_READ) != FR_OK) return -1;

    while (f_gets(line, sizeof(line), &f) != NULL) {
        if (parse_line((const char *)line, NULL, &k)) key = k;
    }
    f_close(&f);
    return key;
}
