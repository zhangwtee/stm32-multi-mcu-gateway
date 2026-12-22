#ifndef __ENCODER_H
#define __ENCODER_H

extern volatile int16_t g_encCount;    /* 旋转累计计数，右转加左转减 */

void Enc_Init(void);
int16_t Enc_Get(void);                 /* 取走并清零累计计数 */

#endif
