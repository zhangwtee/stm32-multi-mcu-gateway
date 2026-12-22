/* ui_forecast.c —— 未来 4 天天气预报页
 *
 * 覆盖在主界面上的全屏页，右滑返回主页。数据来自 S3 的 $FORECAST 帧，
 * 每帧含 4 天（明天起）的天气码+最高/最低温，未收到时全部显示 --。
 * 日期用"周X"表示：从今天星期推算，避免中文字库补"今天/明天"。
 */

#include "lvgl.h"
#include "ui_forecast.h"
#include "ui_home.h"

extern const lv_font_t lv_font_cn_20;

#define C_BG     0x0B1A2B
#define C_ORANGE 0xFFB74D
#define C_CYAN   0x4DD0E1
#define C_WHITE  0xFFFFFF
#define C_SUB    0x90A4AE

forecast_day_t g_forecast[4];
bool g_forecast_received = false;

static lv_obj_t *s_page;
static lv_obj_t *s_day[4];   /* 周X */
static lv_obj_t *s_wx[4];    /* 天气文字 */
static lv_obj_t *s_hi[4];    /* 最高温 */
static lv_obj_t *s_lo[4];    /* 最低温 */

static const char *week_cn[] = {"\344\270\200", "\344\272\214", "\344\270\211", "\345\233\233", "\344\272\224", "\345\205\255", "\346\227\245"};
static int s_today_week = 4;  /* 今天星期 1=一..7=日，由 set_date 同步 */

/* WMO 天气码 -> 中文（字库已含） */
static const char *wx_text(int code)
{
    if (code == 0)               return "\346\231\264";
    if (code == 1 || code == 2)  return "\345\244\232\344\272\221";
    if (code == 3)               return "\351\230\264";
    if (code == 45 || code == 48) return "\351\233\276";
    if (code >= 51 && code <= 57) return "\345\260\217\351\233\250";
    if (code >= 61 && code <= 67) return "\344\270\255\351\233\250";
    if (code >= 71 && code <= 77) return "\351\233\252";
    if (code >= 80 && code <= 82) return "\345\244\247\351\233\250";
    if (code >= 95)              return "\351\233\267\351\230\265\351\233\250";
    return "\345\244\232\344\272\221";
}

static lv_obj_t *label(lv_obj_t *parent, const char *txt,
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

/* 行内小组：宽度随内容，子项垂直居中、按固定 gap 排列 */
static lv_obj_t *row_group(lv_obj_t *parent, lv_coord_t gap)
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

/* 预报行：周X / 天气 / 最高 最低，一行内不同字号统一垂直居中 */
static void row_create(int i)
{
    lv_coord_t y = 44 + i * 42;
    lv_obj_t *row = lv_obj_create(s_page);
    lv_obj_set_size(row, 304, 38);
    lv_obj_set_pos(row, 8, y);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x16283A), 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_radius(row, 6, 0);
    lv_obj_set_style_pad_left(row, 12, 0);
    lv_obj_set_style_pad_right(row, 12, 0);
    lv_obj_set_style_pad_top(row, 0, 0);
    lv_obj_set_style_pad_bottom(row, 0, 0);
    lv_obj_clear_flag(row, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *left = row_group(row, 28);
    s_day[i] = label(left, "\345\221\250--", &lv_font_cn_20, lv_color_hex(C_WHITE), 0, 0);
    s_wx[i]  = label(left, "--", &lv_font_cn_20, lv_color_hex(C_CYAN), 0, 0);

    lv_obj_t *right = row_group(row, 8);
    s_hi[i]  = label(right, "--\302\260", &lv_font_montserrat_16, lv_color_hex(C_ORANGE), 0, 0);
    s_lo[i]  = label(right, "--\302\260", &lv_font_montserrat_16, lv_color_hex(C_CYAN), 0, 0);
}

static void back_event(lv_event_t *e)
{
    (void)e;
    ui_forecast_hide();
}

/* 手势冒泡：只给后代加 BUBBLE，根对象 s_page 自身不加 */
static void gesture_bubble(lv_obj_t *obj)
{
    uint32_t i;
    for (i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        lv_obj_t *ch = lv_obj_get_child(obj, i);
        lv_obj_add_flag(ch, LV_OBJ_FLAG_GESTURE_BUBBLE);
        gesture_bubble(ch);
    }
}

/* 预报页左右滑都回主页：进页面是右滑，沿原方向继续滑也能返回 */
static void fc_gesture(lv_event_t *e)
{
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
        ui_forecast_hide();
    }
}

void ui_forecast_create(void)
{
    s_page = lv_obj_create(lv_scr_act());
    lv_obj_set_size(s_page, 320, 240);
    lv_obj_center(s_page);
    lv_obj_set_style_bg_opa(s_page, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(s_page, lv_color_hex(C_BG), 0);
    lv_obj_set_style_border_width(s_page, 0, 0);
    lv_obj_set_style_pad_all(s_page, 0, 0);
    lv_obj_clear_flag(s_page, LV_OBJ_FLAG_SCROLLABLE);

    /* 标题栏：标题与返回按钮同一行垂直居中，两端对齐 */
    lv_obj_t *hdr = lv_obj_create(s_page);
    lv_obj_set_size(hdr, 304, 26);
    lv_obj_set_pos(hdr, 8, 4);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_clear_flag(hdr, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    label(hdr, "\346\234\252\346\235\2454\345\244\251", &lv_font_cn_20, lv_color_hex(C_WHITE), 0, 0);
    lv_obj_t *back = lv_btn_create(hdr);
    lv_obj_set_size(back, 52, 26);
    lv_obj_set_style_bg_color(back, lv_color_hex(0x37474F), 0);
    lv_obj_set_style_bg_opa(back, 200, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(back, 0, 0);
    lv_obj_set_style_outline_width(back, 0, 0);
    lv_obj_set_style_outline_width(back, 0, LV_STATE_FOCUSED);
    lv_obj_set_style_outline_width(back, 0, LV_STATE_FOCUS_KEY);
    lv_obj_set_style_shadow_width(back, 0, 0);
    lv_obj_set_style_radius(back, 6, 0);
    lv_obj_set_style_pad_all(back, 0, 0);
    lv_obj_t *bt = lv_label_create(back);
    lv_label_set_text(bt, "\350\277\224\345\233\236");
    lv_obj_set_style_text_font(bt, &lv_font_cn_20, 0);
    lv_obj_set_style_text_color(bt, lv_color_hex(C_WHITE), 0);
    lv_obj_center(bt);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, NULL);

    for (int i = 0; i < 4; i++) row_create(i);

    gesture_bubble(s_page);
    lv_obj_add_event_cb(s_page, fc_gesture, LV_EVENT_GESTURE, NULL);

    lv_obj_add_flag(s_page, LV_OBJ_FLAG_HIDDEN);
}

/* 今天星期由主界面的 set_date 透传，用来推算"周X"；星期没变不重刷 */
void ui_forecast_set_week(int week)
{
    if (week < 1 || week > 7 || week == s_today_week) return;
    s_today_week = week;
    ui_forecast_refresh();
}

void ui_forecast_refresh(void)
{
    if (!s_page) return;
    /* 页面不可见时直接返回，切过来时 ui_forecast_show 会重刷 */
    if (lv_obj_has_flag(s_page, LV_OBJ_FLAG_HIDDEN)) return;
    for (int i = 0; i < 4; i++) {
        int w = s_today_week + i + 1;
        while (w > 7) w -= 7;
        lv_label_set_text_fmt(s_day[i], "\345\221\250%s", week_cn[w - 1]);
        if (g_forecast_received) {
            lv_label_set_text(s_wx[i], wx_text(g_forecast[i].code));
            lv_label_set_text_fmt(s_hi[i], "%d\302\260", g_forecast[i].high);
            lv_label_set_text_fmt(s_lo[i], "%d\302\260", g_forecast[i].low);
        } else {
            lv_label_set_text(s_wx[i], "--");
            lv_label_set_text(s_hi[i], "--\302\260");
            lv_label_set_text(s_lo[i], "--\302\260");
        }
    }
}

void ui_forecast_show(void)
{
    lv_obj_clear_flag(s_page, LV_OBJ_FLAG_HIDDEN);
    ui_forecast_refresh();
}

void ui_forecast_hide(void)
{
    lv_obj_add_flag(s_page, LV_OBJ_FLAG_HIDDEN);
}
