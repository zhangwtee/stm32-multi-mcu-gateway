/* app_uart.c —— 与 ESP32-S3 的握手和数据帧解析
 * 帧格式（\r\n 结尾）：
 *   $HELLO*            F103 -> S3，每秒一次
 *   $ACK*              S3 -> F103，收到 HELLO 后回
 *   $TIME,y,mo,d,h,m,s,wday*
 *   $WEATHER,t,humi,code,hi,lo,sunrise,sunset*
 *   $AQI,value*
 *   $WIFI,status,ip*
 *   $FORECAST,code,hi,lo,...*  未来4天（4组）
 * 只有收到 ACK 之后的数据帧才更新界面；超过 9 秒没收到帧判掉线并清空。
 */
#include <string.h>
#include <stdlib.h>
#include "lvgl.h"
#include "usart.h"
#include "ui_home.h"
#include "ui_history.h"
#include "ui_forecast.h"
#include "data_log.h"
#include "sd_log.h"
#include "app_uart.h"
#include "app_f407.h"

#define HELLO_PERIOD_MS  1000U
#define LINK_TIMEOUT_MS  9000U

static bool s_linked = false;
static u32  s_last_hello = 0;
static u32  s_last_rx = 0;
static int  s_last_log_key = -1;
static float s_wx_temp = 0.0f;
static int  s_wx_humi = 0;
static bool s_wx_ready = false;

/* S3 环形缓冲组帧：'$' 起头，'*' 收尾，丢掉 \r\n */
static char s_buf[64];
static u8   s_len;
static bool s_in;

/* WMO 天气码 -> 中文（字库已含这些字） */
static const char *weather_text(int code)
{
    if (code == 0)              return "晴";
    if (code == 1 || code == 2) return "多云";
    if (code == 3)              return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code >= 51 && code <= 57) return "小雨";
    if (code >= 61 && code <= 67) return "中雨";
    if (code >= 71 && code <= 77) return "雪";
    if (code >= 80 && code <= 82) return "大雨";
    if (code >= 95)             return "雷阵雨";
    return "多云";
}

static void split_hhmm(const char *s, int *h, int *m)
{
    *h = 0;
    *m = 0;
    if (!s || strlen(s) < 5) return;
    *h = (s[0] - '0') * 10 + (s[1] - '0');
    *m = (s[3] - '0') * 10 + (s[4] - '0');
}

/* $TIME,y,mo,d,hh,mm,ss,wday —— 整点变化时把缓存的天气写进 SD 卡 */
static void parse_time(char *p)
{
    int y, mo, d, hh, mm, ss, wd;
    if (sscanf(p, "$TIME,%d,%d,%d,%d,%d,%d,%d",
               &y, &mo, &d, &hh, &mm, &ss, &wd) != 7) return;

    /* S3 的 tm_wday: 0=周日..6=周六 -> UI 约定 1=一..7=日 */
    ui_home_set_time(hh, mm, ss);
    {
        int week = wd == 0 ? 7 : wd;  /* S3: 0=周日..6=周六 -> 1..7 */
        ui_home_set_date(mo, d, week);
        ui_forecast_set_week(week);   /* 预报页"周X"跟着今天推算 */
    }

    {
        int key = (mo * 32 + d) * 24 + hh;
        if (s_wx_ready && key != s_last_log_key) {
            float lt;
            int lh, ll;
            bool lok;
            s_last_log_key = key;
            app_f407_get_env(&lt, &lh, &ll, &lok);   /* 同时记本地 F407 的温湿度 */
            sd_log_write(y, mo, d, hh, s_wx_temp, s_wx_humi, lt, lh, lok);
            data_log_push(s_wx_temp, s_wx_humi, lt, lh, lok);
            ui_history_refresh();
        }
    }
}

/* 逐字段取整数，遇到逗号停下并跳过逗号。不用 sscanf 的 %[] 字符集合。 */
static int next_int(char **p)
{
    int v = (int)strtol(*p, p, 10);
    if (**p == ',') (*p)++;
    return v;
}

/* 逐字段取短字符串，遇到逗号或结尾停下 */
static void next_str(char **p, char *out, int max)
{
    int i = 0;
    while (**p && **p != ',' && i < max - 1) out[i++] = *(*p)++;
    out[i] = '\0';
    if (**p == ',') (*p)++;
}

/* $WEATHER,temp,humi,code,hi,lo,sunrise,sunset */
static void parse_weather(char *p)
{
    char *q = p + strlen("$WEATHER,");
    char rise[8], set[8];
    int temp, humi, code, hi, lo;
    int rh, rm, sh, sm;

    temp = next_int(&q);
    humi = next_int(&q);
    code = next_int(&q);
    hi   = next_int(&q);
    lo   = next_int(&q);
    next_str(&q, rise, sizeof(rise));
    next_str(&q, set,  sizeof(set));
    if (rise[0] == '\0' || set[0] == '\0') return;

    s_wx_temp = (float)temp;
    s_wx_humi = humi;
    s_wx_ready = true;

    /* 底部温/湿/光三格由 F407 的 $ENV 传感器帧刷新，这里不再用天气温湿度覆盖 */
    ui_home_set_city("--", temp);   /* 城市名已脱敏，按实际地点改 */
    ui_home_set_weather(weather_text(code), hi, lo);
    split_hhmm(rise, &rh, &rm);
    split_hhmm(set, &sh, &sm);
    ui_home_set_sun(rh, rm, sh, sm);
}

/* $FORECAST,c1,h1,l1,c2,h2,l2,c3,h3,l3,c4,h4,l4 —— 未来4天 */
static void parse_forecast(char *p)
{
    char *q = p + strlen("$FORECAST,");
    int i;
    for (i = 0; i < 4; i++) {
        g_forecast[i].code = next_int(&q);
        g_forecast[i].high = next_int(&q);
        g_forecast[i].low  = next_int(&q);
    }
    g_forecast_received = true;
    ui_forecast_refresh();
}

static void parse_aqi(char *p)
{
    int aqi;
    if (sscanf(p, "$AQI,%d", &aqi) == 1) ui_home_set_aqi(aqi);
}

static void parse_wifi(char *p)
{
    int on;
    if (sscanf(p, "$WIFI,%d", &on) == 1) ui_home_set_wifi(on != 0);
}

void app_uart_init(void)
{
    S3_HEAD = S3_TAIL = 0;
    s_len = 0;
    s_in = false;
    s_linked = false;
    s_last_hello = 0;
    s_last_rx = 0;
    /* 从 SD 最后一条恢复已记录整点，重启后同一小时不重复写；
     * 必须在 sd_log_init() 之后调用 */
    s_last_log_key = sd_log_last_key();
    s_wx_ready = false;
    g_forecast_received = false;
}

/* 处理一帧完整数据（不含首尾 $ *） */
static void handle_frame(char *buf)
{
    u32 now = lv_tick_get();

    if (strcmp(buf, "$ACK") == 0) {
        s_last_rx = now;
        if (!s_linked) {
            s_linked = true;
            ui_home_set_link(true);
        }
        return;
    }
    if (!s_linked) return;

    if      (strncmp(buf, "$TIME,",     6) == 0) { s_last_rx = now; parse_time(buf); }
    else if (strncmp(buf, "$WEATHER,", 9) == 0) { s_last_rx = now; parse_weather(buf); }
    else if (strncmp(buf, "$AQI,",     5) == 0) { s_last_rx = now; parse_aqi(buf); }
    else if (strncmp(buf, "$WIFI,",    6) == 0) { s_last_rx = now; parse_wifi(buf); }
    else if (strncmp(buf, "$FORECAST,", 10) == 0) { s_last_rx = now; parse_forecast(buf); }
}

void app_uart_poll(void)
{
    u32 now = lv_tick_get();
    u8 c;

    /* 未握手也要持续发 HELLO，S3 才会在开机后补发 ACK */
    if (now - s_last_hello >= HELLO_PERIOD_MS) {
        s_last_hello = now;
        printf("$HELLO*\r\n");
    }

    if (s_linked && now - s_last_rx > LINK_TIMEOUT_MS) {
        s_linked = false;
        /* 不清 s_last_log_key：重连后还是同一整点就不再写第二条 */
        g_forecast_received = false;
        ui_home_set_link(false);
    }

    /* 环形缓冲逐字节组帧，多帧排队不丢；一次 poll 处理完积压的所有帧 */
    while (S3_TAIL != S3_HEAD) {
        c = S3_RX[S3_TAIL];
        S3_TAIL = (u8)((S3_TAIL + 1) % S3_RX_SIZE);

        if (c == '$') {
            s_in = true;
            s_len = 0;
            s_buf[s_len++] = '$';   /* 保留帧头：handle_frame/parse_* 都按 "$ACK"/"$TIME,"… 匹配 */
        } else if (c == '*' && s_in) {
            s_buf[s_len] = '\0';
            s_in = false;
            handle_frame(s_buf);
        } else if (s_in) {
            if (s_len < sizeof(s_buf) - 1) s_buf[s_len++] = (char)c;
            else s_in = false;   /* 超长帧丢弃，等下一个 $ 重新起帧 */
        }
        /* \r \n 自然被忽略（不在 $...* 内） */
    }
}
