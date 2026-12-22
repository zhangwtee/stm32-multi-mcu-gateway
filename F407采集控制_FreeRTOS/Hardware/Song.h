#ifndef __SONG_H
#define __SONG_H

extern volatile uint8_t g_songIdx;    /* 当前音符序号，Watch 看播放进度 */
extern volatile uint8_t g_songNote;   /* 当前音符编号，0=休止 */

void Song_Init(void);
void Song_Tone(uint16_t hz);          /* 直接发某个频率，0=停 */
void Song_Play(uint8_t id);           /* 阻塞播放，整首几秒，只能在任务里调 */

#endif
