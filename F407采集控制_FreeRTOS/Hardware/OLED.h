#ifndef __OLED_H
#define __OLED_H

/* 16x16 汉字索引，顺序与 OLED_Cn.h 字模表一致 */
#define CN_WEN     0   /* 温 */
#define CN_DU      1   /* 度 */
#define CN_SHI     2   /* 湿 */
#define CN_GUANG   3   /* 光 */
#define CN_QING    4   /* 倾 */
#define CN_JIAO    5   /* 角 */
#define CN_BAO     6   /* 报 */
#define CN_JING    7   /* 警 */
#define CN_QUIET   8   /* 静 */
#define CN_YIN     9   /* 音 */
#define CN_LIAN   10   /* 链 */
#define CN_LU     11   /* 路 */
#define CN_XU     12   /* 序 */
#define CN_HAO    13   /* 号 */
#define CN_ZHAO   14   /* 照 */
#define CN_XUAN   15   /* 选 */
#define CN_YE     16   /* 页 */

void OLED_Init(void);
void OLED_Clear(void);
void OLED_ShowChar(uint8_t Line, uint8_t Column, char Char);
void OLED_ShowCn(uint8_t Line, uint8_t Column, uint8_t Index);
void OLED_ShowString(uint8_t Line, uint8_t Column, char *String);
void OLED_ShowNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowSignedNum(uint8_t Line, uint8_t Column, int32_t Number, uint8_t Length);
void OLED_ShowHexNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);
void OLED_ShowBinNum(uint8_t Line, uint8_t Column, uint32_t Number, uint8_t Length);

#endif
