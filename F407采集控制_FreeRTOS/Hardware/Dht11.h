#ifndef __DHT11_H
#define __DHT11_H

void Dht_Init(void);
uint8_t Dht_Read(uint8_t *humi, int16_t *temp10);   /* 读一次：成功返回 1，humi 单位 %，temp10 单位 0.1℃ */

#endif
