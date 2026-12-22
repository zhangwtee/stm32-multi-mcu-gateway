#ifndef __PARAM_H
#define __PARAM_H

extern volatile uint32_t g_paramSeq;    /* 最近一次有效参数的序号，0=没有保存过 */

uint8_t Param_Load(void);               /* 上电调一次：读到有效参数就覆盖 g_mute/g_alarmTemp10，返回 1；否则返回 0 保持默认值 */
uint8_t Param_Save(void);               /* 把当前 g_mute/g_alarmTemp10 存成一条新记录，成功返回 1 */

#endif
