#ifndef _FUNC_USER_TIME_H
#define _FUNC_USER_TIME_H

#include "include.h"

//时间控件注册位置
enum {
    USER_TIME_TOP = 0,      //顶部小时间（所有用户页）
    USER_TIME_HOME,         //主页大时间
};

//时间显示控件组：时 + 冒号 + 分（冒号单独拆出用于闪烁）
typedef struct {
    widget_text_t *hour;
    widget_text_t *colon;
    widget_text_t *min;
    s16 y;
    u8 hour_val;
    u8 min_val;
    bool colon_on;
    bool blink;             //冒号是否按秒闪烁
    bool hidden;            //整体隐藏(隐藏期间不参与冒号闪烁刷新)
} user_time_view_t;

//创建时间控件组并按当前时间初始化，id 指定注册位置
void func_user_time_view_create(user_time_view_t *view, u8 id, widget_page_t *parent, u32 font, s16 y);

//整体显示/隐藏指定注册位置的时间控件组
void func_user_time_set_visible(u8 id, bool visible);

//刷新所有已注册时间控件（由 MSG_SYS_1S 统一调用）
void func_user_time_refresh(void);

//清除已注册时间控件句柄（页面窗体销毁时调用，避免悬空指针）
void func_user_time_clear(void);

//临时窗体（切页预览）创建期间暂停注册时间控件句柄
void func_user_time_register_enable(bool enable);

#endif // _FUNC_USER_TIME_H
