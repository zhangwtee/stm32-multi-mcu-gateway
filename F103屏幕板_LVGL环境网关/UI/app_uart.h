#ifndef APP_UART_H
#define APP_UART_H

/* ESP32-S3 串口帧解析，主循环周期调用。
 * 链路：F103 每 1 秒发 $HELLO*，S3 回 $ACK*；握手成功后 S3 才发数据帧。
 * 未握手或超时收不到帧，界面全部显示 --。
 */
void app_uart_init(void);
void app_uart_poll(void);

#endif
