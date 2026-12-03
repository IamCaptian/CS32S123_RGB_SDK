#ifndef _FUNC_USER_HOME_H
#define _FUNC_USER_HOME_H

#include "include.h"

//创建用户主页窗体（固定背景 + 固定导航栏 + 4 页可滑动内容）
compo_form_t *func_user_home_form_create(void);

//设置当前页对应的导航栏选中态（0~3）
void func_user_home_page_set(u8 idx);

#if VIDEO_PLAY_EN && TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
bool func_user_home_avi_hw_ready(void);
bool func_user_home_avi_de_pipe_ready(void);
bool func_user_home_avi_de_pipe_prepare(u16 first_row, s16 page_offset, u8 slot);
bool func_user_home_avi_de_pipe_start(u16 *pixels, u8 slot);
bool func_user_home_avi_de_pipe_busy(void);
u16 *func_user_home_avi_de_pipe_finish(u8 slot, u32 *wait_ms);
bool func_user_home_avi_hw_prepare(u16 first_row, u16 rows, s16 page_offset);
u16 *func_user_home_avi_hw_blend(u16 *pixels, u16 rows, u32 *cache_ms, u32 *wait_ms);
void func_user_home_avi_blend(u16 *pixels, u16 first_row, u16 rows, s16 page_offset);
bool func_user_home_avi_overlay_prepare(compo_form_t *frm);
void func_user_home_avi_overlay_release(void);
#endif

#endif // _FUNC_USER_HOME_H
