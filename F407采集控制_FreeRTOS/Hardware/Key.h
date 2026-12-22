#ifndef __KEY_H
#define __KEY_H

void Key_Init(void);
uint8_t Key_Scan(void);     /* 每 20ms 调一次：0=无 1=短按(松开时) 2=长按(按住 1s 触发一次) */

#endif
