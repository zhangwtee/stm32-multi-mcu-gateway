/* data_log.c —— 24 小时温湿度数据缓冲与统计
 *
 * 数据按小时存，环形覆盖 24 点。board 上把 push 换成写 SD 卡、
 * get 换成从卡里读即可，界面层不用改。
 */

#include "data_log.h"

#ifdef SIMULATOR
#include <math.h>
#endif

static log_point_t s_log[LOG_HOURS];
static int s_count;   /* 已写入点数，未满时 < 24 */

int data_log_count(void)
{
    return s_count;
}

void data_log_push(float temp, int humi, float loc_temp, int loc_humi, bool loc_ok)
{
    int i;
    if (s_count < LOG_HOURS) {
        i = s_count++;
    } else {
        /* 整体左移一位，末尾放最新——24 点直接对应 chart 的 24 列 */
        for (i = 0; i < LOG_HOURS - 1; i++) s_log[i] = s_log[i + 1];
        i = LOG_HOURS - 1;
    }
    s_log[i].temp = temp;
    s_log[i].humi = humi;
    s_log[i].loc_temp = loc_temp;
    s_log[i].loc_humi = loc_humi;
    s_log[i].loc_ok = loc_ok;
}

log_point_t data_log_get(int i)
{
    if (s_count == 0) {
        log_point_t zero = {0, 0, 0, 0, false};
        return zero;
    }
    if (i < 0) i = 0;
    if (i >= LOG_HOURS) i = LOG_HOURS - 1;

    /* 未满时前面补最早的一点，避免 chart 左侧空白跳变 */
    if (s_count < LOG_HOURS && i < LOG_HOURS - s_count)
        i = LOG_HOURS - s_count;
    return s_log[i - (LOG_HOURS - s_count)];
}

void data_log_today(float *t_hi, float *t_lo, int *h_hi, int *h_lo)
{
    int i;
    *t_hi = -100.0f;
    *t_lo = 100.0f;
    *h_hi = 0;
    *h_lo = 100;

    for (i = 0; i < s_count; i++) {
        float t = s_log[i].temp;
        int h = s_log[i].humi;
        if (t > *t_hi) *t_hi = t;
        if (t < *t_lo) *t_lo = t;
        if (h > *h_hi) *h_hi = h;
        if (h < *h_lo) *h_lo = h;
    }
    if (s_count == 0) {
        *t_hi = *t_lo = 0;
        *h_hi = *h_lo = 0;
    }
}

#ifdef SIMULATOR
void data_log_sim_fill(void)
{
    int i;
    s_count = LOG_HOURS;
    for (i = 0; i < LOG_HOURS; i++) {
        /* 正弦日变化：凌晨最低、午后最高，湿度反相 */
        float phase = (i - 6) * 2.0f * 3.14159f / 24.0f;
        s_log[i].temp = 26.0f + 6.0f * sinf(phase) + (i % 3) * 0.2f;
        s_log[i].humi = 60 - (int)(15.0f * sinf(phase)) + (i % 4);
        s_log[i].loc_temp = s_log[i].temp - 1.5f;
        s_log[i].loc_humi = s_log[i].humi + 3;
        s_log[i].loc_ok = true;
    }
}
#endif
