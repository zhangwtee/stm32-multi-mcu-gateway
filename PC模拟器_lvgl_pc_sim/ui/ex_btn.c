/* ex_btn.c —— 改写自官方例程 examples/widgets/btn/lv_example_btn_1.c
 *
 * ┌──────────── 原版 ────────────┬──────────── 改版 ────────────┐
 * │ 两个按钮，默认配色            │ 两个按钮 + 自定义颜色和尺寸    │
 * │ 点击后用 LV_LOG_USER 打印     │ 点击后把结果显示在屏幕上的标签  │
 * │ 窗口默认主题、白色背景        │ 深色背景，看得清按钮颜色       │
 * └──────────────────────────────┴──────────────────────────────┘
 *
 * 第三个改动最关键：原版只在控制台打印，你在窗口里什么都看不见。
 * 改成写标签，才真正演示了"数据变化 -> 界面更新"这条链路。
 */

#include "lvgl.h"

/*********************
 *      变量
 *********************/

static lv_obj_t * g_tip;      /* 屏幕上那行提示文字 */
static uint32_t   g_clicks;   /* 普通按钮被点了几次 */

/*********************
 *    事件回调
 *********************/

/* 原版这个函数只有两句 LV_LOG_USER，改版把它变成"更新界面" */
static void event_handler(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t * btn = lv_event_get_target(e);

    if(code == LV_EVENT_CLICKED) {
        /* 普通按钮：每点一次计数加一 */
        g_clicks++;
        lv_label_set_text_fmt(g_tip, "Clicked  %u", (unsigned)g_clicks);
    }
    else if(code == LV_EVENT_VALUE_CHANGED) {
        /* 可切换按钮：点一下在 ON/OFF 之间翻转。
         * 注意它触发的是 VALUE_CHANGED 而不是 CLICKED ——
         * 一个对象只要加了 LV_OBJ_FLAG_CHECKABLE，点击事件就变成这个。 */
        if(lv_obj_has_state(btn, LV_STATE_CHECKED)) {
            lv_label_set_text(g_tip, "Toggled  ON");
            lv_obj_set_style_bg_color(btn, lv_palette_main(LV_PALETTE_ORANGE), 0);
        }
        else {
            lv_label_set_text(g_tip, "Toggled  OFF");
            lv_obj_set_style_bg_color(btn, lv_palette_main(LV_PALETTE_GREEN), 0);
        }
    }
}

/*********************
 *    界面入口
 *********************/

void ex_btn_start(void)
{
    g_clicks = 0;

    /* 改版①：屏幕刷成深色，不然看不出按钮的颜色变化 */
    lv_obj_t * scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x1B2430), 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);

    /* ---------- 按钮 1：普通按钮 ---------- */
    lv_obj_t * btn1 = lv_btn_create(scr);
    lv_obj_align(btn1, LV_ALIGN_CENTER, 0, -70);

    /* 改版②：原版没写尺寸，用默认的 100x50；这里放大到 220x72 */
    lv_obj_set_size(btn1, 220, 72);
    lv_obj_set_style_bg_color(btn1, lv_palette_main(LV_PALETTE_BLUE), 0);

    /* LV_EVENT_ALL 表示"所有事件都送进这个回调"，回调里再按 code 分支 */
    lv_obj_add_event_cb(btn1, event_handler, LV_EVENT_ALL, NULL);

    lv_obj_t * label = lv_label_create(btn1);
    lv_label_set_text(label, "Click me");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_center(label);        /* 文字在按钮里居中 */

    /* ---------- 按钮 2：可切换按钮 ---------- */
    lv_obj_t * btn2 = lv_btn_create(scr);
    lv_obj_align(btn2, LV_ALIGN_CENTER, 0, 20);
    lv_obj_set_size(btn2, 220, 72);
    lv_obj_set_style_bg_color(btn2, lv_palette_main(LV_PALETTE_GREEN), 0);

    /* 关键一行：加上这个标志，按钮就有了"开/关"两种状态 */
    lv_obj_add_flag(btn2, LV_OBJ_FLAG_CHECKABLE);
    lv_obj_add_event_cb(btn2, event_handler, LV_EVENT_ALL, NULL);

    label = lv_label_create(btn2);
    lv_label_set_text(label, "Toggle");
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_center(label);

    /* ---------- 改版③：把结果显示在屏幕上 ---------- */
    g_tip = lv_label_create(scr);
    lv_label_set_text(g_tip, "Press a button");
    lv_obj_set_style_text_font(g_tip, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(g_tip, lv_palette_main(LV_PALETTE_AMBER), 0);
    lv_obj_align(g_tip, LV_ALIGN_CENTER, 0, 110);
}
