#ifndef __SENSOR_H
#define __SENSOR_H

void Sensor_Init(void);
uint8_t Light_Read(void);       /* 光照 0~100% */
uint16_t Light_Raw(void);       /* ADC 原始值 0~4095 */

#endif
