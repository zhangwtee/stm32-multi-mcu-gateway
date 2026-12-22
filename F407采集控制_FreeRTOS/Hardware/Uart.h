#ifndef __UART_H
#define __UART_H

void Uart_Init(void);
void Uart_Send(const char *s);      /* 阻塞发送字符串 */
uint8_t Uart_Get(uint8_t *b);       /* 从接收缓冲取 1 字节：1=取到 0=空 */

#endif
