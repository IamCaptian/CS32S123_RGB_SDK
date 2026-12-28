#ifndef _FUNC_USER_HOME_H
#define _FUNC_USER_HOME_H

#include "include.h"

//创建用户主页窗体
compo_form_t *func_user_home_form_create(void);

#if !TUYA_HOME_LAYOUT_EN
//主页消息处理，返回 true 表示已消费
bool func_user_home_message(size_msg_t msg);
#endif

//创建带 50% 透明底图的页面图标
void func_user_page_icon_create(compo_form_t *frm, u32 res, s16 x, s16 y);

//页面图标 2x2 网格布局（底图宽 226、高 204）
#define USER_PAGE_ICON_DX       125
#define USER_PAGE_ICON_Y_TOP    145
#define USER_PAGE_ICON_Y_BOT    310

#endif // _FUNC_USER_HOME_H
