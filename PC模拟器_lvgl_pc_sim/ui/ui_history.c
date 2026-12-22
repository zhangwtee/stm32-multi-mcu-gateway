/* ui_history.c —— 24 小时温湿度历史页
 *
 * 覆盖在主界面上的全屏页，隐藏/显示切换。曲线用 LVGL chart 双 Y 轴：
 * 左轴温度 -20~40°C（橙/黄），右轴湿度 0~100%（青/绿）。底部四个数是今日高低。
 * 数据源统一走 data_log_*，板子上接 SD 卡后此文件不用改。
 */

#include "lvgl.h"
#include "ui_history.h"
#include "data_log.h"

extern const lv_font_t lv_font_cn_20;

#define C_BG      0x0B1A2B
#define C_ORANGE  0xFFB74D
#define C_CYAN    0x4DD0E1
#define C_WHITE   0xFFFFFF
#define C_SUB     0x90A4AE
#define C_ACCENT  0x26C6DA
#define C_YELLOW  0xFFD54F
#define C_GREEN   0x66BB6A

static lv_obj_t *s_page;
static lv_obj_t *s_chart;
static lv_chart_series_t *s_temp_ser;
static lv_chart_series_t *s_humi_ser;
static lv_chart_series_t *s_loc_temp_ser;
static lv_chart_series_t *s_loc_humi_ser;
static lv_obj_t *s_thi, *s_tlo, *s_hhi, *s_hlo;
static lv_obj_t *s_empty;     /* 没有真实记录时盖在曲线区上的提示 */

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

/* 统计小卡：标题 + 数值纵向居中排布 */
static lv_obj_t *stat_card(lv_obj_t *parent, const char *name,
                           lv_color_t c, lv_coord_t x)
{
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, 76, 44);
    lv_obj_set_pos(card, x, 186);
    lv_obj_set_style_bg_color(card, lv_color_hex(0x16283A), 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 6, 0);
    lv_obj_set_style_pad_all(card, 0, 0);
    lv_obj_set_style_pad_row(card, 2, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    label(card, name, &lv_font_cn_20, c, 0, 0);
    return label(card, "--", &lv_font_montserrat_16,
                 lv_color_hex(C_WHITE), 0, 0);
}

static void back_event(lv_event_t *e)
{
    (void)e;
    ui_history_hide();
}

/* 手势冒泡：只给后代加 GESTURE_BUBBLE，根对象 s_page 自身不加，
 * 手势正好停在 s_page 上被回调接住。 */
static void gesture_bubble(lv_obj_t *obj)
{
    uint32_t i;
    for (i = 0; i < lv_obj_get_child_cnt(obj); i++) {
        lv_obj_t *ch = lv_obj_get_child(obj, i);
        lv_obj_add_flag(ch, LV_OBJ_FLAG_GESTURE_BUBBLE);
        gesture_bubble(ch);
    }
}

/* 历史页左右滑都回主页：进页面是左滑，沿原方向继续滑也能返回 */
static void hist_gesture(lv_event_t *e)
{
    lv_dir_t dir = lv_indev_get_gesture_dir(lv_indev_get_act());
    if (dir == LV_DIR_LEFT || dir == LV_DIR_RIGHT) {
        ui_history_hide();
    }
}

void ui_history_create(void)
{
    s_page = lv_obj_create(lv_scr_act());
    lv_obj_set_size(s_page, 320, 240);
    lv_obj_center(s_page);
    /* 主题已关闭，obj 默认背景透明；设为不透明才能盖住主页画面 */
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

    label(hdr, "24小时温湿度", &lv_font_cn_20,
          lv_color_hex(C_WHITE), 0, 0);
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
    lv_label_set_text(bt, "返回");
    lv_obj_set_style_text_font(bt, &lv_font_cn_20, 0);
    lv_obj_set_style_text_color(bt, lv_color_hex(C_WHITE), 0);
    lv_obj_center(bt);
    lv_obj_add_event_cb(back, back_event, LV_EVENT_CLICKED, NULL);

    /* 图例：四个标签等距排一行，垂直居中 */
    lv_obj_t *lg = lv_obj_create(s_page);
    lv_obj_set_size(lg, 304, 21);
    lv_obj_set_pos(lg, 8, 34);
    lv_obj_set_style_bg_opa(lg, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lg, 0, 0);
    lv_obj_set_style_pad_all(lg, 0, 0);
    lv_obj_clear_flag(lg, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(lg, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(lg, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    label(lg, "天气温", &lv_font_cn_20, lv_color_hex(C_ORANGE), 0, 0);
    label(lg, "本地温", &lv_font_cn_20, lv_color_hex(C_YELLOW), 0, 0);
    label(lg, "天气湿", &lv_font_cn_20, lv_color_hex(C_CYAN), 0, 0);
    label(lg, "本地湿", &lv_font_cn_20, lv_color_hex(C_GREEN), 0, 0);

    /* 曲线：24 点，双 Y 轴 */
    s_chart = lv_chart_create(s_page);
    lv_obj_set_size(s_chart, 304, 124);
    lv_obj_set_pos(s_chart, 8, 56);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, LOG_HOURS);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, -20, 40);
    lv_chart_set_range(s_chart, LV_CHART_AXIS_SECONDARY_Y, 0, 100);
    lv_chart_set_axis_tick(s_chart, LV_CHART_AXIS_PRIMARY_X, 4, 2, 6, 1, true, false);
    lv_chart_set_axis_tick(s_chart, LV_CHART_AXIS_PRIMARY_Y, 4, 2, 4, 1, true, false);
    lv_chart_set_axis_tick(s_chart, LV_CHART_AXIS_SECONDARY_Y, 0, 0, 0, 0, false, false);
    lv_obj_set_style_bg_color(s_chart, lv_color_hex(0x16283A), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_chart, 0, 0);
    lv_obj_set_style_outline_width(s_chart, 0, 0);
    lv_obj_set_style_radius(s_chart, 8, 0);
    lv_obj_set_style_line_color(s_chart, lv_color_hex(0x2A3F52), LV_PART_MAIN);
    lv_obj_set_style_text_color(s_chart, lv_color_hex(C_SUB), LV_PART_MAIN);
    lv_obj_set_style_line_width(s_chart, 2, LV_PART_ITEMS);

    s_temp_ser = lv_chart_add_series(s_chart, lv_color_hex(C_ORANGE), LV_CHART_AXIS_PRIMARY_Y);
    s_humi_ser = lv_chart_add_series(s_chart, lv_color_hex(C_CYAN), LV_CHART_AXIS_SECONDARY_Y);
    s_loc_temp_ser = lv_chart_add_series(s_chart, lv_color_hex(C_YELLOW), LV_CHART_AXIS_PRIMARY_Y);
    s_loc_humi_ser = lv_chart_add_series(s_chart, lv_color_hex(C_GREEN), LV_CHART_AXIS_SECONDARY_Y);

    /* 今日高低四张卡 */
    s_thi = stat_card(s_page, "最高温", lv_color_hex(C_ORANGE), 8);
    s_tlo = stat_card(s_page, "最低温", lv_color_hex(C_CYAN), 88);
    s_hhi = stat_card(s_page, "最高湿", lv_color_hex(C_ORANGE), 168);
    s_hlo = stat_card(s_page, "最低湿", lv_color_hex(C_CYAN), 248);

    s_empty = label(s_page, "NO DATA", &lv_font_montserrat_16,
                    lv_color_hex(C_SUB), 126, 108);
    lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);

    /* 右滑翻页：手势冒泡到 s_page 处理 */
    gesture_bubble(s_page);
    lv_obj_add_event_cb(s_page, hist_gesture, LV_EVENT_GESTURE, NULL);

    lv_obj_add_flag(s_page, LV_OBJ_FLAG_HIDDEN);
}

void ui_history_refresh(void)
{
    if (!s_chart) return;
    /* 页面不可见时直接返回，切过来时 ui_history_show 会重刷 */
    if (lv_obj_has_flag(s_page, LV_OBJ_FLAG_HIDDEN)) return;

    if (data_log_count() == 0) {
        /* 没有 SD 卡记录就不画假曲线，统计位也留空 */
        lv_obj_add_flag(s_chart, LV_OBJ_FLAG_HIDDEN);
        lv_obj_clear_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(s_thi, "--");
        lv_label_set_text(s_tlo, "--");
        lv_label_set_text(s_hhi, "--");
        lv_label_set_text(s_hlo, "--");
        return;
    }

    lv_obj_clear_flag(s_chart, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(s_empty, LV_OBJ_FLAG_HIDDEN);
    {
        int n = data_log_count();
        for (int i = 0; i < LOG_HOURS; i++) {
            log_point_t p;
            /* 没有记录的小时留空，不用最早的一点拉出假平线 */
            if (i < LOG_HOURS - n) {
                lv_chart_set_value_by_id(s_chart, s_temp_ser, i, LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(s_chart, s_humi_ser, i, LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(s_chart, s_loc_temp_ser, i, LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(s_chart, s_loc_humi_ser, i, LV_CHART_POINT_NONE);
                continue;
            }
            p = data_log_get(i);
            /* chart 只收整数：温度取整摄氏度，趋势图精度够用 */
            lv_chart_set_value_by_id(s_chart, s_temp_ser, i, (lv_coord_t)p.temp);
            lv_chart_set_value_by_id(s_chart, s_humi_ser, i, (lv_coord_t)p.humi);
            if (p.loc_ok) {
                lv_chart_set_value_by_id(s_chart, s_loc_temp_ser, i,
                                         (lv_coord_t)(p.loc_temp + 0.5f));
                lv_chart_set_value_by_id(s_chart, s_loc_humi_ser, i, (lv_coord_t)p.loc_humi);
            } else {
                /* 该整点 F407 离线或 DHT11 无效：本地两条线断开 */
                lv_chart_set_value_by_id(s_chart, s_loc_temp_ser, i, LV_CHART_POINT_NONE);
                lv_chart_set_value_by_id(s_chart, s_loc_humi_ser, i, LV_CHART_POINT_NONE);
            }
        }
    }
    lv_chart_refresh(s_chart);

    float thi, tlo;
    int hhi, hlo;
    data_log_today(&thi, &tlo, &hhi, &hlo);
    int t10h = (int)(thi * 10), t10l = (int)(tlo * 10);
    lv_label_set_text_fmt(s_thi, "%d.%d", t10h / 10, t10h % 10);
    lv_label_set_text_fmt(s_tlo, "%d.%d", t10l / 10, t10l % 10);
    lv_label_set_text_fmt(s_hhi, "%d", hhi);
    lv_label_set_text_fmt(s_hlo, "%d", hlo);
}

void ui_history_show(void)
{
    lv_obj_clear_flag(s_page, LV_OBJ_FLAG_HIDDEN);
    ui_history_refresh();
}

void ui_history_hide(void)
{
    lv_obj_add_flag(s_page, LV_OBJ_FLAG_HIDDEN);
}
