#include "stm32f4xx.h"
#include "SI2C.h"
#include "MPU6050_Reg.h"

#define MPU_ADDR 0xD0

static void MPU_WriteReg(uint8_t Reg, uint8_t Data)
{
	SI2C_Start();
	SI2C_Send(MPU_ADDR);
	SI2C_RecvAck();
	SI2C_Send(Reg);
	SI2C_RecvAck();
	SI2C_Send(Data);
	SI2C_RecvAck();
	SI2C_Stop();
}

static uint8_t MPU_ReadReg(uint8_t Reg)
{
	uint8_t Data;

	SI2C_Start();
	SI2C_Send(MPU_ADDR);
	SI2C_RecvAck();
	SI2C_Send(Reg);
	SI2C_RecvAck();

	SI2C_Start();
	SI2C_Send(MPU_ADDR | 0x01);
	SI2C_RecvAck();
	Data = SI2C_Recv();
	SI2C_SendAck(1);
	SI2C_Stop();

	return Data;
}

void MPU_Init(void)
{
	SI2C_Init();

	MPU_WriteReg(MPU6050_PWR_MGMT_1, 0x01);		/* 唤醒，时钟用 X 轴陀螺 */
	MPU_WriteReg(MPU6050_PWR_MGMT_2, 0x00);
	MPU_WriteReg(MPU6050_SMPLRT_DIV, 0x09);		/* 采样率 1kHz/(1+9)=100Hz */
	MPU_WriteReg(MPU6050_CONFIG, 0x06);			/* 低通滤波 5Hz */
	MPU_WriteReg(MPU6050_GYRO_CONFIG, 0x18);	/* 陀螺 ±2000°/s */
	MPU_WriteReg(MPU6050_ACCEL_CONFIG, 0x18);	/* 加速度 ±16g */
}

uint8_t MPU_GetID(void)
{
	return MPU_ReadReg(MPU6050_WHO_AM_I);
}

/* 读三轴加速度和三轴角速度原始值（±16g / ±2000°/s 量程） */
void MPU_Read(int16_t *AccX, int16_t *AccY, int16_t *AccZ,
              int16_t *GyroX, int16_t *GyroY, int16_t *GyroZ)
{
	uint8_t H, L;

	H = MPU_ReadReg(MPU6050_ACCEL_XOUT_H);
	L = MPU_ReadReg(MPU6050_ACCEL_XOUT_L);
	*AccX = (H << 8) | L;

	H = MPU_ReadReg(MPU6050_ACCEL_YOUT_H);
	L = MPU_ReadReg(MPU6050_ACCEL_YOUT_L);
	*AccY = (H << 8) | L;

	H = MPU_ReadReg(MPU6050_ACCEL_ZOUT_H);
	L = MPU_ReadReg(MPU6050_ACCEL_ZOUT_L);
	*AccZ = (H << 8) | L;

	H = MPU_ReadReg(MPU6050_GYRO_XOUT_H);
	L = MPU_ReadReg(MPU6050_GYRO_XOUT_L);
	*GyroX = (H << 8) | L;

	H = MPU_ReadReg(MPU6050_GYRO_YOUT_H);
	L = MPU_ReadReg(MPU6050_GYRO_YOUT_L);
	*GyroY = (H << 8) | L;

	H = MPU_ReadReg(MPU6050_GYRO_ZOUT_H);
	L = MPU_ReadReg(MPU6050_GYRO_ZOUT_L);
	*GyroZ = (H << 8) | L;
}
