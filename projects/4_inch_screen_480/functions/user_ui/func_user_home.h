#ifndef _FUNC_USER_HOME_H
#define _FUNC_USER_HOME_H

#include "include.h"

//创建用户主页窗体（固定背景 + 固定导航栏 + 4 页可滑动内容）
compo_form_t *func_user_home_form_create(void);

//设置当前页对应的导航栏选中态（0~3）
void func_user_home_page_set(u8 idx);

#if VIDEO_PLAY_EN && TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
void func_user_home_avi_blend(u16 *pixels, u16 first_row, u16 rows, s16 page_offset);
bool func_user_home_avi_overlay_prepare(compo_form_t *frm);
void func_user_home_avi_overlay_release(void);
#endif

#endif // _FUNC_USER_HOME_H
