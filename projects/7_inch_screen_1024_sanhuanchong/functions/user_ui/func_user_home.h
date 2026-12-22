#ifndef _FUNC_USER_HOME_H
#define _FUNC_USER_HOME_H

#include "include.h"

//创建用户主页窗体（纯红色背景，固定不滚动，无翻页）
compo_form_t *func_user_home_form_create(void);

//保留接口（主页不再翻页，内部为空实现）
void func_user_home_page_set(u8 idx);

#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
//主页 overlay 增量合成（无 AVI 版，仿 4 寸 AVI overlay 方案）
bool func_user_home_overlay_prepare(compo_form_t *frm, s16 page_offset);
void func_user_home_overlay_release(void);
bool func_user_home_overlay_compose(void *frame, s16 page_offset);
bool func_user_home_overlay_de_active(void);
#endif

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
