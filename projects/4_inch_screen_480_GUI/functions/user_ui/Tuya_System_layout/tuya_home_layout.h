#ifndef _TUYA_HOME_LAYOUT_H
#define _TUYA_HOME_LAYOUT_H

#include "include.h"
#include "tuya_layout_manage.h"

//创建涂鸦版本主页窗体（当前档位 2/4/6/8 键布局）
compo_form_t *tuya_home_form_create(void);

//主页按键/触摸消息处理，返回 true 表示已消费
bool tuya_home_message(size_msg_t msg);

//主页当前选择的布局档位
const tuya_layout_t *tuya_home_layout_current(void);

//主页当前档位是否显示底部导航栏(空调/新风/地暖等页面跟随此判定)
bool tuya_home_layout_navbar_enabled(void);

//热切换主页布局档位：更新主页档位并立即重排主页键控件(仅主页生效)
bool tuya_home_layout_switch(tuya_layout_id_e id);

//更新主页布局档位(不在主页时仅记录，进入主页时生效)
void tuya_home_layout_set(tuya_layout_id_e id);

//从任意任务请求切换主页布局：投递到 UI 消息队列，由 UI 线程执行
void tuya_home_layout_request(tuya_layout_id_e id);

#endif // _TUYA_HOME_LAYOUT_H
