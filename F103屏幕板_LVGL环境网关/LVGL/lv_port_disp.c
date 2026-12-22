#include "lvgl.h"
#include "lcd.h"
#include "lv_port_disp.h"

/* 横屏 320x240。显示缓冲 320x20 行单缓冲，64KB RAM 下留足内存池和栈 */
#define LCD_X_SIZE  320
#define LCD_Y_SIZE  240
#define DISP_BUF_LINES  20
static lv_color_t disp_buf[LCD_X_SIZE * DISP_BUF_LINES];
static lv_disp_draw_buf_t draw_buf;

static void disp_flush(lv_disp_drv_t *drv, const lv_area_t *area, lv_color_t *color_p)
{
    LCD_Color_Fill(area->x1, area->y1, area->x2, area->y2, (u16 *)color_p);
    lv_disp_flush_ready(drv);
}

void lv_port_disp_init(void)
{
    LCD_Init();
    LCD_Display_Dir(1);              /* 横屏 320x240，与模拟器界面一致 */
    LCD_Clear(BLACK);

    lv_disp_draw_buf_init(&draw_buf, disp_buf, NULL, LCD_X_SIZE * DISP_BUF_LINES);

    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.hor_res = LCD_X_SIZE;
    disp_drv.ver_res = LCD_Y_SIZE;
    disp_drv.flush_cb = disp_flush;
    disp_drv.draw_buf = &draw_buf;
    lv_disp_drv_register(&disp_drv);
}
