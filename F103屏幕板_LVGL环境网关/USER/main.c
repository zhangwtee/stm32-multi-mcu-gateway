#include "sys.h"
#include "delay.h"
#include "usart.h"
#include "led.h"
#include "lcd.h"
#include "lvgl.h"
#include "lv_port_disp.h"
#include "lv_port_indev.h"
#include "lv_port_tick.h"
#include "ui_home.h"
#include "ui_history.h"
#include "ui_forecast.h"
#include "data_log.h"
#include "sd_log.h"
#include "app_uart.h"
#include "app_f407.h"

int main(void)
{
    int i;
    log_point_t pts[LOG_HOURS];
    int n;

    delay_init();
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_2);
    uart_init(9600);
    app_f407_init();
    LED_Init();

    /* SD 卡先初始化挂载：背景图从卡里读，必须在界面创建之前 */
    sd_log_init();
    app_uart_init();           /* 在 sd_log_init 之后，读最后一条记录初始化日志整点 */

    lv_init();
    lv_port_tick_init();
    lv_port_disp_init();
    lv_port_indev_init();
    lv_fs_fatfs_init();        /* 注册 S: 盘符，让 LVGL 能从 SD 读 BG.BIN */

    ui_home_create();
    ui_history_create();
    ui_forecast_create();
    ui_home_set_link(false);   /* 未握手前所有数据位保持 -- */


    /* 历史曲线只显示 SD 卡读出的真实记录，读不到就保持空 */
    n = sd_log_read_last(pts, LOG_HOURS);
    for (i = 0; i < n; i++) {
        data_log_push(pts[i].temp, pts[i].humi,
                      pts[i].loc_temp, pts[i].loc_humi, pts[i].loc_ok);
    }
    ui_history_refresh();

    while (1) {
        app_uart_poll();
        app_f407_poll();
        lv_timer_handler();
        delay_ms(5);
    }
}
