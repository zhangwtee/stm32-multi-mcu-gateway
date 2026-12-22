/* ui_home.c —— 旅行天气时钟风格主界面，320x240 横屏
 *
 * 布局：背景骑车插画 / 顶部深色栏(大号时间+日期星期) / 右上温度范围天气
 *       中部留白露插画 / 底部三张温湿度光照卡 / 左下地点右下当前温度
 * 数据通过 ui_home_set_* 更新，串口收到 F407/ESP32 数据后调用即可。
 * 中文字库与背景图由 ui/gen_assets.py 生成，含中文和 RGB565 数组。
 */

#include "lvgl.h"
#include "ui_home.h"
#include "ui_history.h"
#include "ui_forecast.h"
#include "data_log.h"
#include "app_f407.h"

extern const lv_font_t lv_font_cn_20;
/* 模拟器把背景图编成 C 数组（板子上从 SD 卡读 S:bg.bin / S:bgnight.bin） */
extern const lv_img_dsc_t ui_bg_cycling;
extern const lv_img_dsc_t ui_bgnight;

static lv_obj_t *s_time;
static lv_obj_t *s_date;
static lv_obj_t *s_weather;
static lv_obj_t *s_range;
static lv_obj_t *s_city;
static lv_obj_t *s_cur_temp;
static lv_obj_t *s_wifi;
static lv_obj_t *s_temp;
static lv_obj_t *s_humi;
static lv_obj_t *s_light;
static lv_obj_t *s_sun_bar;   /* 白天进度条 */
static lv_obj_t *s_sun_dot;   /* 进度条上的当前时刻圆点 */
static lv_obj_t *s_aqi;       /* AQI 徽章 */
static lv_obj_t *s_mute_btn;  /* 报警静音按钮 */
static lv_obj_t *s_mute_lbl;
static bool s_mute = false;   /* 与 F407 同步的静音状态 */
static bool s_mute_clicked;   /* 本地点过静音按钮，短时间内忽略在途旧回显 */
static uint32_t s_mute_tick;
#define MUTE_ECHO_MS 600      /* F407 上报周期 500ms，多留 100ms */
static bool s_f407_online = false; /* F407 离线时按钮变灰且点击无效 */
static lv_obj_t *s_rise;      /* 日出时间文字 */
static lv_obj_t *s_set;       /* 日落时间文字 */
static int s_rise_min = 6 * 60 + 12;  /* 日出 06:12，分钟数 */
static int s_set_min  = 18 * 60 + 48; /* 日落 18:48 */
static lv_obj_t *s_bg;                /* 背景图对象，昼夜切换时换源 */
static bool s_is_night = false;       /* 当前是否夜景背景 */
static int s_now_h = 12, s_now_m = 0; /* 最近一次收到的时间，供日落后刷新用 */
/* 上次写入的值，数据没变就不重设标签，减少 LVGL 重绘 */
static int s_last_h = -1, s_last_m = -1;
static int s_last_mon = -1, s_last_day = -1, s_last_week = -1;
static int s_last_t10 = 0x7FFFFFFF, s_last_humi = -1, s_last_light = -1;
static int s_last_aqi = -1;
static int s_last_wifi = -1;

/* 深色叠加层的文字配色：亮字配半透明黑条，保证压在插画上仍可读 */
#define C_CYAN     0x4DD0E1
#define C_WHITE    0xFFFFFF
#define C_YELLOW   0xFFD54F
#define C_ORANGE   0xFFB74D
#define C_GREEN    0x66BB6A
#define C_RED      0xEF5350
#define C_OFF      0x455A64
#define C_MASK     0x0B1A2B
#define C_CARD     0x13263B
#define C_SUB      0x90A4AE

static const char *week_cn[] = {"一", "二", "三", "四", "五", "六", "日"};

/* 卡片：统一圆角、不透明底色、无边框；内部纵向 flex，内容整体垂直居中 */
static lv_obj_t *card_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                             lv_coord_t w, lv_coord_t h)
{
    lv_obj_t *c = lv_obj_create(parent);
    lv_obj_set_size(c, w, h);
    lv_obj_set_pos(c, x, y);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD), 0);
    lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(c, 0, 0);
    lv_obj_set_style_radius(c, 10, 0);
    lv_obj_set_style_pad_left(c, 12, 0);
    lv_obj_set_style_pad_right(c, 12, 0);
    lv_obj_set_style_pad_top(c, 0, 0);
    lv_obj_set_style_pad_bottom(c, 0, 0);
    lv_obj_set_style_pad_row(c, 0, 0);
    lv_obj_clear_flag(c, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(c, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);
    return c;
}

static lv_obj_t *label_create(lv_obj_t *parent, const char *txt,
                              const lv_font_t *font, lv_color_t color,
                              lv_coord_t x, lv_coord_t y)
{
    lv_obj_t *l = lv_label_create(parent);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, color, 0);
    lv_obj_set_pos(l, x, y);
    return l;
}

/* 行容器：占满卡片内容宽度，子项交叉轴居中、两端对齐，间距自动分配。
 * 不再手动算 y / 基线：不同字号放同一行也自动对齐到同一条水平中线。 */
static lv_obj_t *flex_row(lv_obj_t *parent, lv_coord_t gap)
{
    lv_obj_t *r = lv_obj_create(parent);
    lv_obj_set_width(r, lv_pct(100));
    lv_obj_set_height(r, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(r, 0, 0);
    lv_obj_set_style_pad_all(r, 0, 0);
    lv_obj_set_style_pad_column(r, gap, 0);
    lv_obj_clear_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return r;
}

/* 行内小组：宽度随内容收缩，子项垂直居中、固定 gap 紧挨排列 */
static lv_obj_t *flex_group(lv_obj_t *parent, lv_coord_t gap)
{
    lv_obj_t *g = lv_obj_create(parent);
    lv_obj_set_size(g, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(g, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g, 0, 0);
    lv_obj_set_style_pad_all(g, 0, 0);
    lv_obj_set_style_pad_column(g, gap, 0);
    lv_obj_clear_flag(g, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(g, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    return g;
}

/* 按钮统一样式：按下时降低底色不透明度给反馈 */
static lv_obj_t *btn_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y,
                            lv_coord_t w, lv_coord_t h, uint32_t bg)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg), 0);
    lv_obj_set_style_bg_opa(btn, 200, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_outline_width(btn, 0, 0);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(btn, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_set_style_radius(btn, 6, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    return btn;
}

/* 太阳轨迹 + 昼夜背景：按当前时间在日出~日落间的比例移动圆点；
 * 日出前/日落后切到夜景背景。只在昼夜状态翻转时换图源，避免每帧重解码闪烁。 */
static void sun_update(void)
{
    int now = s_now_h * 60 + s_now_m;
    int span = s_set_min - s_rise_min;
    int v = 0;
    bool night;
    if (span > 0) {
        if (now <= s_rise_min) v = 0;
        else if (now >= s_set_min) v = 100;
        else v = (now - s_rise_min) * 100 / span;
    }
    lv_bar_set_value(s_sun_bar, v, LV_ANIM_OFF);
    /* 圆点跟着 indicator 末端：轨道容器 108 宽，条在 x=4 宽 100，圆点 x=v 正好居中在条末端 */
    lv_obj_set_x(s_sun_dot, v);

    night = (now < s_rise_min || now >= s_set_min);
    if (night != s_is_night) {
        s_is_night = night;
        if (s_bg) lv_img_set_src(s_bg, night ? &ui_bgnight : &ui_bg_cycling);
    }
}

/* AQI 徽章：数值 + 按等级变色（优绿/良黄/轻度橙/污染红） */
static void aqi_update(int aqi)
{
    lv_color_t c;
    if (aqi <= 50)      c = lv_color_hex(C_GREEN);
    else if (aqi <= 100) c = lv_color_hex(C_YELLOW);
    else if (aqi <= 150) c = lv_color_hex(C_ORANGE);
    else                c = lv_color_hex(C_RED);
    lv_label_set_text_fmt(s_aqi, "%d", aqi);
    lv_obj_set_style_text_color(s_aqi, c, 0);
}

/* 底部数据卡：标题在上、数值在下，整体居中；标题统一用次要色，减少配色数量 */
static lv_obj_t *data_card(lv_obj_t *parent, const char *name, const char *val,
                           lv_coord_t x)
{
    lv_obj_t *card = card_create(parent, x, 178, 96, 52);
    lv_obj_set_style_pad_left(card, 4, 0);
    lv_obj_set_style_pad_right(card, 4, 0);
    lv_obj_set_style_pad_row(card, 2, 0);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    label_create(card, name, &lv_font_cn_20, lv_color_hex(C_SUB), 0, 0);
    /* 数值用 Montserrat：等宽数字、带小数点和度数 */
    return label_create(card, val, &lv_font_montserrat_20,
                        lv_color_hex(C_WHITE), 0, 0);
}

/* 图表入口：切到 24 小时历史页 */
static void chart_event(lv_event_t *e)
{
    (void)e;
    ui_history_show();
}

/* 手势冒泡：只给容器的后代加 GESTURE_BUBBLE，容器自身不加。
 * LVGL 手势从按下对象往上冒，遇到第一个没 BUBBLE 的对象就把事件发给它；
 * 让后代都带 BUBBLE、根不带，手势就正好停在根上被回调接住。 */
static void gesture_bubble(lv_obj_t *obj)
{
    uint32_t i;
    for (i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        lv_obj_t *ch = lv_obj_get_child(obj, i);
        lv_obj_add_flag(ch, LV_OBJ_FLAG_GESTURE_BUBBLE);
        gesture_bubble(ch);
    }
}

/* 主页左滑进历史页，右滑进未来4天预报页 */
static void home_gesture(lv_event_t *e)
{
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    if (dir == LV_DIR_LEFT)  ui_history_show();
    else if (dir == LV_DIR_RIGHT) ui_forecast_show();
}

/* 按静音状态刷按钮文字和底色 */
static void mute_apply(bool m)
{
    s_mute = m;
    lv_label_set_text(s_mute_lbl, s_mute ? "已静音" : "静音");
    if (s_f407_online) {
        lv_obj_set_style_bg_color(s_mute_btn,
            lv_color_hex(s_mute ? C_RED : 0x243A52), 0);
    }
}

/* 报警静音开关：点一下切换，发 $MUTE,1/0* 给 F407，状态由 $ENV 回显同步；F407 离线时无效。
 * 点击后先本地翻转，$MUTE 生效前已在路上的旧 $ENV 回显（带旧值）在 MUTE_ECHO_MS 内忽略。 */
static void mute_event(lv_event_t *e)
{
    (void)e;
    if (!s_f407_online) return;
    s_mute_clicked = true;
    s_mute_tick = lv_tick_get();
    mute_apply(!s_mute);
    app_f407_mute(s_mute ? 1 : 0);
}

void ui_home_create(void)
{
    lv_obj_t *scr = lv_scr_act();

    /* 底色兜底：SD 卡没插或没有 BG.BIN 时至少是深色，不会花屏 */
    lv_obj_t *base = lv_obj_create(scr);
    lv_obj_set_size(base, 320, 240);
    lv_obj_set_pos(base, 0, 0);
    lv_obj_set_style_bg_color(base, lv_color_hex(C_MASK), 0);
    lv_obj_set_style_bg_opa(base, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(base, 0, 0);
    lv_obj_set_style_pad_all(base, 0, 0);
    lv_obj_clear_flag(base, LV_OBJ_FLAG_SCROLLABLE);

    /* 背景插画从 SD 卡读取，不占 Flash；读不到时露出上面的底色 */
    s_bg = lv_img_create(scr);
    lv_img_set_src(s_bg, &ui_bg_cycling);
    lv_obj_set_size(s_bg, 320, 240);
    lv_obj_center(s_bg);

    /* 压暗背景插画：图案退成底纹，前景卡片和文字才清晰 */
    lv_obj_t *dim = lv_obj_create(scr);
    lv_obj_set_size(dim, 320, 240);
    lv_obj_set_pos(dim, 0, 0);
    lv_obj_set_style_bg_color(dim, lv_color_hex(C_MASK), 0);
    lv_obj_set_style_bg_opa(dim, 200, 0);
    lv_obj_set_style_border_width(dim, 0, 0);
    lv_obj_set_style_radius(dim, 0, 0);
    lv_obj_set_style_pad_all(dim, 0, 0);
    lv_obj_clear_flag(dim, LV_OBJ_FLAG_SCROLLABLE);

    /* 顶栏卡片：第一行 时间 / 天气+当前温度，第二行 日期 / 温度范围 */
    lv_obj_t *top = card_create(scr, 8, 8, 304, 68);
    {
        lv_obj_t *r1 = flex_row(top, 0);
        s_time = label_create(r1, "--:--", &lv_font_montserrat_32,
                              lv_color_hex(C_CYAN), 0, 0);
        lv_obj_t *wx = flex_group(r1, 8);
        s_weather = label_create(wx, "--", &lv_font_cn_20,
                                 lv_color_hex(C_WHITE), 0, 0);
        s_cur_temp = label_create(wx, "--°C", &lv_font_montserrat_34,
                                  lv_color_hex(C_WHITE), 0, 0);

        lv_obj_t *r2 = flex_row(top, 0);
        s_date = label_create(r2, "--月--日", &lv_font_cn_20,
                              lv_color_hex(C_WHITE), 0, 0);
        s_range = label_create(r2, "--~--°C", &lv_font_montserrat_16,
                               lv_color_hex(C_SUB), 0, 0);
    }

    /* 日出日落卡片：日出 / 时间 / 进度条 / 时间 / 日落，一行垂直居中 */
    lv_obj_t *sun = card_create(scr, 8, 84, 304, 44);
    {
        lv_obj_t *sr = flex_row(sun, 0);
        label_create(sr, "日出", &lv_font_cn_20, lv_color_hex(C_SUB), 0, 0);
        s_rise = label_create(sr, "--:--", &lv_font_montserrat_12,
                              lv_color_hex(C_WHITE), 0, 0);

        /* 轨道容器 108x8：进度条占中间 100，两端各留 4 给圆点不越界 */
        lv_obj_t *track = lv_obj_create(sr);
        lv_obj_set_size(track, 108, 8);
        lv_obj_set_style_bg_opa(track, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(track, 0, 0);
        lv_obj_set_style_pad_all(track, 0, 0);
        lv_obj_clear_flag(track, LV_OBJ_FLAG_SCROLLABLE);

        s_sun_bar = lv_bar_create(track);
        lv_obj_set_size(s_sun_bar, 100, 6);
        lv_obj_set_pos(s_sun_bar, 4, 1);
        lv_obj_set_style_bg_color(s_sun_bar, lv_color_hex(0x243A52), LV_PART_MAIN);
        lv_obj_set_style_bg_color(s_sun_bar, lv_color_hex(C_ORANGE), LV_PART_INDICATOR);
        lv_obj_set_style_radius(s_sun_bar, 3, LV_PART_MAIN);
        lv_obj_set_style_radius(s_sun_bar, 3, LV_PART_INDICATOR);

        /* 当前时刻圆点，跟着进度走 */
        s_sun_dot = lv_obj_create(track);
        lv_obj_set_size(s_sun_dot, 8, 8);
        lv_obj_set_pos(s_sun_dot, 0, 0);
        lv_obj_set_style_bg_color(s_sun_dot, lv_color_hex(C_WHITE), 0);
        lv_obj_set_style_border_width(s_sun_dot, 0, 0);
        lv_obj_set_style_radius(s_sun_dot, 4, 0);
        lv_obj_set_style_pad_all(s_sun_dot, 0, 0);
        lv_obj_clear_flag(s_sun_dot, LV_OBJ_FLAG_SCROLLABLE);

        s_set = label_create(sr, "--:--", &lv_font_montserrat_12,
                             lv_color_hex(C_WHITE), 0, 0);
        label_create(sr, "日落", &lv_font_cn_20, lv_color_hex(C_SUB), 0, 0);
    }

    /* 状态栏卡片：城市 / WiFi / 图表入口 / 静音 / AQI */
    lv_obj_t *status = card_create(scr, 8, 136, 304, 34);
    {
        lv_obj_t *st = flex_row(status, 0);
        s_city = label_create(st, "--", &lv_font_cn_20,
                              lv_color_hex(C_WHITE), 0, 0);
        s_wifi = label_create(st, LV_SYMBOL_WIFI, &lv_font_montserrat_14,
                              lv_color_hex(C_OFF), 0, 0);

        lv_obj_t *chart_btn = btn_create(st, 0, 0, 34, 24, 0x243A52);
        lv_obj_t *cb = lv_label_create(chart_btn);
        lv_label_set_text(cb, LV_SYMBOL_LIST);
        lv_obj_set_style_text_font(cb, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(cb, lv_color_hex(C_WHITE), 0);
        lv_obj_center(cb);
        lv_obj_add_event_cb(chart_btn, chart_event, LV_EVENT_CLICKED, NULL);

        /* 报警静音开关：点一下切换，F407 的 $ENV 回显同步状态；默认离线灰色 */
        s_mute_btn = btn_create(st, 0, 0, 72, 24, 0x263238);
        s_mute_lbl = lv_label_create(s_mute_btn);
        lv_label_set_text(s_mute_lbl, "静音");
        lv_obj_set_style_text_font(s_mute_lbl, &lv_font_cn_20, 0);
        lv_obj_set_style_text_color(s_mute_lbl, lv_color_hex(C_SUB), 0);
        lv_obj_center(s_mute_lbl);
        lv_obj_add_event_cb(s_mute_btn, mute_event, LV_EVENT_CLICKED, NULL);

        /* AQI 标签与数值作为一个小组紧挨着，垂直居中对齐 */
        lv_obj_t *aq = flex_group(st, 6);
        label_create(aq, "AQI", &lv_font_montserrat_12,
                     lv_color_hex(C_SUB), 0, 0);
        s_aqi = label_create(aq, "--", &lv_font_montserrat_18,
                             lv_color_hex(C_GREEN), 0, 0);
    }

    /* 底部数据区：三张等宽卡片，温/湿/光 */
    s_temp  = data_card(scr, "温", "--°C", 8);
    s_humi  = data_card(scr, "湿", "--%",  112);
    s_light = data_card(scr, "光", "--",   216);

    /* 左滑翻页：先让全部子对象把手势冒泡上来，再在 scr 上接手势 */
    gesture_bubble(scr);
    lv_obj_add_event_cb(scr, home_gesture, LV_EVENT_GESTURE, NULL);
}

void ui_home_set_time(int hour, int min, int sec)
{
    (void)sec;  /* 界面只显示到分，秒留给日志时间戳 */
    if (hour == s_last_h && min == s_last_m) return;  /* 同一分钟不重绘 */
    s_last_h = hour; s_last_m = min;
    lv_label_set_text_fmt(s_time, "%02d:%02d", hour, min);
    s_now_h = hour; s_now_m = min;
    sun_update();  /* 太阳圆点 + 昼夜背景跟着当前时刻走 */
}

void ui_home_set_date(int mon, int day, int week)
{
    const char *w = (week >= 1 && week <= 7) ? week_cn[week - 1] : "";
    if (mon == s_last_mon && day == s_last_day && week == s_last_week) return;
    s_last_mon = mon; s_last_day = day; s_last_week = week;
    lv_label_set_text_fmt(s_date, "%02d月%02d日 周%s", mon, day, w);
}

void ui_home_set_weather(const char *text, int hi, int lo)
{
    lv_label_set_text(s_weather, text);
    lv_label_set_text_fmt(s_range, "%d~%d°C", lo, hi);
}

void ui_home_set_city(const char *city, int temp)
{
    lv_label_set_text(s_city, city);
    lv_label_set_text_fmt(s_cur_temp, "%d°C", temp);
}

void ui_home_set_sun(int rise_h, int rise_m, int set_h, int set_m)
{
    s_rise_min = rise_h * 60 + rise_m;
    s_set_min  = set_h * 60 + set_m;
    lv_label_set_text_fmt(s_rise, "%02d:%02d", rise_h, rise_m);
    lv_label_set_text_fmt(s_set,  "%02d:%02d", set_h,  set_m);
    sun_update();  /* 日出日落更新后重判昼夜 */
}

void ui_home_set_aqi(int aqi)
{
    if (aqi == s_last_aqi) return;
    s_last_aqi = aqi;
    aqi_update(aqi);
}

void ui_home_set_sensor(float temp, int humi, int light)
{
    /* LVGL 内置 printf 不支持 %f，整数拆分显示一位小数；四舍五入避免 7.2 变 7.1 */
    int t10 = (int)(temp * 10 + (temp >= 0 ? 0.5f : -0.5f));
    int a = t10 < 0 ? -t10 : t10;
    if (t10 != s_last_t10) {
        s_last_t10 = t10;
        lv_label_set_text_fmt(s_temp, "%s%d.%d°C", t10 < 0 ? "-" : "", a / 10, a % 10);
    }
    if (humi != s_last_humi) {
        s_last_humi = humi;
        lv_label_set_text_fmt(s_humi, "%d%%", humi);
    }
    if (light != s_last_light) {
        s_last_light = light;
        lv_label_set_text_fmt(s_light, "%d", light);
    }
}

void ui_home_clear_sensor(void)
{
    if (s_last_t10 != 0x7FFFFFFF) { s_last_t10 = 0x7FFFFFFF; lv_label_set_text(s_temp, "--°C"); }
    if (s_last_humi != -1)        { s_last_humi = -1;        lv_label_set_text(s_humi, "--%"); }
    if (s_last_light != -1)       { s_last_light = -1;       lv_label_set_text(s_light, "--"); }
}

void ui_home_set_light(int light)
{
    if (light == s_last_light) return;
    s_last_light = light;
    lv_label_set_text_fmt(s_light, "%d", light);
}

void ui_home_set_wifi(bool on)
{
    if ((on ? 1 : 0) == s_last_wifi) return;
    s_last_wifi = on ? 1 : 0;
    lv_obj_set_style_text_color(s_wifi,
        lv_color_hex(on ? C_GREEN : C_RED), 0);
}

void ui_home_set_mute(int on)
{
    bool m = (on != 0);
    if (m == s_mute) return;
    if (s_mute_clicked && lv_tick_elaps(s_mute_tick) < MUTE_ECHO_MS) return;
    mute_apply(m);
}

void ui_home_set_f407(bool on)
{
    if (on == s_f407_online) return;
    s_f407_online = on;
    if (on) {
        lv_obj_set_style_bg_color(s_mute_btn,
            lv_color_hex(s_mute ? C_RED : 0x243A52), 0);
        lv_obj_set_style_text_color(s_mute_lbl, lv_color_hex(C_WHITE), 0);
    } else {
        lv_obj_set_style_bg_color(s_mute_btn, lv_color_hex(0x263238), 0);
        lv_obj_set_style_text_color(s_mute_lbl, lv_color_hex(C_SUB), 0);
    }
}

void ui_home_set_link(bool on)
{
    if (on) return;  /* 连接后由各 set_* 填真实值，这里只负责清空 */
    /* 清空后把缓存也失效，重连时同样的值才会重新写入 */
    s_last_h = -1; s_last_m = -1;
    s_last_mon = -1; s_last_day = -1; s_last_week = -1;
    s_last_t10 = 0x7FFFFFFF; s_last_humi = -1; s_last_light = -1;
    s_last_aqi = -1;
    s_last_wifi = -1;
    lv_label_set_text(s_time, "--:--");
    lv_label_set_text(s_date, "--月--日");
    lv_label_set_text(s_weather, "--");
    lv_label_set_text(s_range, "--~--°C");
    lv_label_set_text(s_city, "--");
    lv_label_set_text(s_cur_temp, "--°C");
    lv_label_set_text(s_temp, "--°C");
    lv_label_set_text(s_humi, "--%");
    lv_label_set_text(s_light, "--");
    lv_label_set_text(s_rise, "--:--");
    lv_label_set_text(s_set, "--:--");
    lv_label_set_text(s_aqi, "--");
    lv_obj_set_style_text_color(s_wifi, lv_color_hex(C_OFF), 0);
}

/* 模拟器专用：周期刷新数据，演示"数据变化 -> 界面更新"链路 */
#ifdef SIMULATOR
static void sim_tick(lv_timer_t *timer)
{
    static int step = 0;
    float temp = 25.0f + (step % 10) * 0.1f;
    int humi = 56 + (step % 6);
    int light = 300 + (step % 8) * 10;
    int min = step % 60;
    int hour = 15 + (step / 12) % 6;   /* 15~20 点循环，跨日落看昼夜切换 */

    ui_home_set_time(hour, min, step % 60);
    ui_home_set_date(6, 4, 4);
    /* 预报页模拟数据：首次填入，周X由星期 4 推算 */
    if (step == 0) {
        int codes[4] = {0, 2, 61, 3};
        int his[4] = {36, 34, 28, 30};
        int los[4] = {26, 25, 22, 23};
        for (int i = 0; i < 4; i++) {
            g_forecast[i].code = codes[i];
            g_forecast[i].high = his[i];
            g_forecast[i].low  = los[i];
        }
        g_forecast_received = true;
        ui_forecast_refresh();
    }
    ui_home_set_weather("多云", 36, 26);
    ui_home_set_city("--", 33);
    ui_home_set_sun(6, 12, 18, 48);           /* 日出/日落时间，驱动太阳条与昼夜切换 */
    ui_home_set_aqi(30 + (step % 14) * 10);  /* 30~160 循环，展示徽章变色 */
    ui_home_set_sensor(temp, humi, light);
    ui_home_set_wifi(step % 10 < 8);
    ui_home_set_f407(true);                   /* 模拟 F407 在线，静音按钮可点 */
    ui_home_set_mute((step / 20) & 1);        /* 每 10 秒切一次静音状态 */
    /* 曲线用 sim_fill 造的 24 小时数据，不再每次 push（否则冲成一条直线）。
     * 板子上改成按小时 push 真实读数即可。 */
    step++;
}

void ui_home_sim_start(void)
{
    lv_timer_create(sim_tick, 500, NULL);
}
#endif
