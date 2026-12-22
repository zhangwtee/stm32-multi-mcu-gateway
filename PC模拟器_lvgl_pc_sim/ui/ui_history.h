#ifndef UI_HISTORY_H
#define UI_HISTORY_H

void ui_history_create(void);       /* 创建历史页，初始隐藏 */
void ui_history_show(void);         /* 切到历史页并刷新数据 */
void ui_history_hide(void);         /* 切回主界面 */
void ui_history_refresh(void);      /* 数据更新后重画曲线和统计 */

#endif
