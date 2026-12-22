#ifndef __PROTO_H
#define __PROTO_H

/* 与 F103 屏幕板的通信状态和本地状态（Watch 可见） */
extern volatile uint8_t g_link;         /* 1=F103 在线（3s 内收到过 $HELLO*） */
extern volatile uint8_t g_mute;         /* 1=报警静音 */
extern volatile int16_t g_alarmTemp10;  /* 报警温度阈值 0.1℃ */

void Proto_Poll(void);                  /* 每 20ms 调：取字节、拆帧、处理命令、判掉线 */
void Proto_SendEnv(uint8_t light, int16_t temp10, int16_t tilt,
                   uint8_t buzz, uint8_t humi, uint8_t dhtTemp);   /* 500ms 调一次；humi=255/dhtTemp=127 表示无效 */

#endif
