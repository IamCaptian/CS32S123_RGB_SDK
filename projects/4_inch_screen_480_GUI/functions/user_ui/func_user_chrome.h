#ifndef _FUNC_USER_CHROME_H
#define _FUNC_USER_CHROME_H

#include "include.h"

//主页页签索引（顺序与底部导航图标一致）
enum {
    USER_PAGE_HOME = 0,
    USER_PAGE_SCENE,
    USER_PAGE_DEVICE,
    USER_PAGE_AC,
    USER_PAGE_FRESH,
    USER_PAGE_CNT,
};

//创建用户页面窗体：固定背景 + 固定导航栏 + 当前页签选中态
compo_form_t *func_user_page_form_create(u8 active_idx);

//处理公共导航栏点击/滑动切页，返回 true 表示消息已消费
bool func_user_page_message(u8 active_idx, size_msg_t msg);

#endif // _FUNC_USER_CHROME_H
