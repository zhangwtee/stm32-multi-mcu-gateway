#ifndef __MYI2C_H
#define __MYI2C_H

void SI2C_Init(void);
void SI2C_Start(void);
void SI2C_Stop(void);
void SI2C_Send(uint8_t Byte);
uint8_t SI2C_Recv(void);
void SI2C_SendAck(uint8_t AckBit);
uint8_t SI2C_RecvAck(void);

#endif
