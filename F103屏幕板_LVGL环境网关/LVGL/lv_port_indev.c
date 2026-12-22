#include "lvgl.h"
#include "touch.h"
#include "lv_port_indev.h"

static void tp_read(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    (void)drv;
    static lv_coord_t last_x = 0, last_y = 0;
    bool pressed = false;

    tp_dev.scan(0);
    if(tp_dev.sta & TP_PRES_DOWN) {
        last_x = tp_dev.x[0];
        last_y = tp_dev.y[0];
        pressed = true;
    }

    data->point.x = last_x;
    data->point.y = last_y;
    data->state = pressed ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

void lv_port_indev_init(void)
{
    TP_Init();
    /* 横屏 320x240：若触摸左右/上下颠倒，改 touch.c 中 tp_dev.touchtype 或校准参数 */

    static lv_indev_drv_t indev_drv;
    lv_indev_drv_init(&indev_drv);
    indev_drv.type = LV_INDEV_TYPE_POINTER;
    indev_drv.read_cb = tp_read;
    /* 电阻屏滑动偏慢，默认阈值(速度3/位移50)容易判不出手势，放宽到可稳定触发 */
    indev_drv.gesture_min_velocity = 1;
    indev_drv.gesture_limit = 30;
    lv_indev_drv_register(&indev_drv);
}
