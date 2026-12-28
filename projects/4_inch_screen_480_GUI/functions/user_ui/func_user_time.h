#ifndef _FUNC_USER_TIME_H
#define _FUNC_USER_TIME_H

#include "include.h"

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

//---------------- 通用时间控件组（无全局注册，任意页面可独立创建并自行刷新） ----------------
void func_user_time_view_create(user_time_view_t *view, widget_page_t *parent, u32 font, s16 y, bool blink);
void func_user_time_view_refresh(user_time_view_t *view, u8 hour, u8 min, bool colon_on);
void func_user_time_view_set_visible(user_time_view_t *view, bool visible);

//---------------- 顶部小时间（所有用户页公共，由公共页面框架创建，MSG_SYS_1S 统一刷新） ----------------
void func_user_time_top_create(user_time_view_t *view, widget_page_t *parent, u32 font, s16 y);
void func_user_time_refresh(void);

//清除顶部小时间句柄（页面窗体销毁时调用，避免悬空指针）
void func_user_time_clear(void);

//临时窗体（切页预览）创建期间暂停注册顶部小时间句柄
void func_user_time_register_enable(bool enable);

#endif // _FUNC_USER_TIME_H
