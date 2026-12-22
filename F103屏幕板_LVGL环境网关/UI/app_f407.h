#ifndef APP_F407_H
#define APP_F407_H

#include <stdbool.h>

/* 与 F407 采集控制板的串口通信（USART2：PA2=TX、PA3=RX，9600 8N1）
 * F103 每秒发 $HELLO*\r\n，F407 回 $ACK*\r\n 并每 500ms 发 $ENV,...*\r\n
 * 收到 ENV 更新主界面底部温/湿/光三格；3 秒收不到帧清成 --
 */
void app_f407_init(void);
void app_f407_poll(void);
void app_f407_mute(int on);     /* 发 $MUTE,0/1*\r\n */
bool app_f407_online(void);     /* F407 链路是否在线（3s 内收到过 $ENV） */
/* 取最近一次 $ENV 的本地环境值：ok=false 表示 F407 离线或 DHT11 无效 */
void app_f407_get_env(float *temp, int *humi, int *light, bool *ok);

#endif
