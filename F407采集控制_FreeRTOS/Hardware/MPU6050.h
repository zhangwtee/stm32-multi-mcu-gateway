#ifndef __MPU6050_H
#define __MPU6050_H

void MPU_Init(void);
uint8_t MPU_GetID(void);
void MPU_Read(int16_t *AccX, int16_t *AccY, int16_t *AccZ,
              int16_t *GyroX, int16_t *GyroY, int16_t *GyroZ);

#endif
