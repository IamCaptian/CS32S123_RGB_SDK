#ifndef _FUNC_USER_CHROME_H
#define _FUNC_USER_CHROME_H

#include "include.h"

//主页页签索引（顺序与底部导航图标一致：主页、设备、空调、新风、地暖）
enum {
    USER_PAGE_HOME = 0,
    USER_PAGE_DEVICE,
    USER_PAGE_AC,
    USER_PAGE_FRESH,
    USER_PAGE_FLOORHEAT,
    USER_PAGE_CNT,
};

//创建用户页面窗体：固定背景 + 固定导航栏 + 当前页签选中态
compo_form_t *func_user_page_form_create(u8 active_idx);

//处理公共导航栏点击/滑动切页，返回 true 表示消息已消费
bool func_user_page_message(u8 active_idx, size_msg_t msg);

//显示/隐藏公共底部导航栏(背景条 + 页签图标)，不影响顶部小时间
void func_user_page_navbar_set_visible(bool visible);

//查询当前公共页面框架导航栏是否处于显示状态(页面可据此选择对应底图)
bool func_user_page_navbar_is_visible(void);

#endif // _FUNC_USER_CHROME_H
