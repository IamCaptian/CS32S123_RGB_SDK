#ifndef _TUYA_HOME_LAYOUT_H
#define _TUYA_HOME_LAYOUT_H

#include "include.h"
#include "tuya_layout_manage.h"

//布局切换事件消息起始值：事件值 = EVT_TUYA_LAYOUT_SWITCH_BASE + 档位ID
#define EVT_TUYA_LAYOUT_SWITCH_BASE     0x210

//创建涂鸦版本主页窗体（当前档位 2/4/6/8 键布局）
compo_form_t *tuya_home_form_create(void);

//主页按键/触摸消息处理，返回 true 表示已消费
bool tuya_home_message(size_msg_t msg);

//热切换主页布局档位：更新全局档位并立即重排主页键控件
bool tuya_home_layout_switch(tuya_layout_id_e id);

//从任意任务请求切换布局：投递到 UI 消息队列，由 UI 线程执行
void tuya_home_layout_request(tuya_layout_id_e id);

#endif // _TUYA_HOME_LAYOUT_H
