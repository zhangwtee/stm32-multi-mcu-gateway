#ifndef __USART_H
#define __USART_H
#include "stdio.h"	
#include "sys.h" 
//////////////////////////////////////////////////////////////////////////////////	 

//STM32F103ZE核心板
//USART3（PB10=TX、PB11=RX）接 ESP32-S3；USART1 留给 CH340K 烧录/调试

//********************************************************************************

#define USART_REC_LEN  			200  	//定义最大接收字节数 200
#define EN_USART3_RX 			1		//使能（1）/禁止（0）串口3接收
#define S3_RX_SIZE 128		//S3 环形缓冲深度
	  	
extern u8  USART_RX_BUF[USART_REC_LEN]; //接收缓冲,最大USART_REC_LEN个字节.末字节为换行符 
extern u16 USART_RX_STA;         		//接收状态标记	
extern volatile u8 S3_RX[S3_RX_SIZE];
extern volatile u8 S3_HEAD;
extern volatile u8 S3_TAIL;
//如果想串口中断接收，请不要注释以下宏定义
void uart_init(u32 bound);
#endif


