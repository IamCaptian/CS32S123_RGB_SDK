#include "include.h"
#include "func.h"
#include "func_user_home.h"
#include "func_user_chrome.h"
#include "func_user_time.h"
#if TUYA_HOME_LAYOUT_EN
#include "Tuya_System_layout/tuya_home_layout.h"
#endif

#if !TUYA_HOME_LAYOUT_EN
//主页按钮图标（仅用于占位区分页面）
static const u32 home_btn_icon[4] = {
    UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_READ_BIN,
};
static user_time_view_t home_time;         //主页大时间句柄
#endif

//创建用户主页窗体
compo_form_t *func_user_home_form_create(void)
{
#if TUYA_HOME_LAYOUT_EN
    return tuya_home_form_create();
#else
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_HOME);

    //主页大时间
    func_user_time_view_create(&home_time, frm->page_body,
                               UI_BUF_0FONT_FONT_NUM_72_BIN, 104, true);

    //大时间下方：天气图标 + 温度（小号字体，天气汉字暂不显示）
    widget_icon_t *weather_icon = widget_icon_create(frm->page_body, UI_BUF_WEATHER_ICON_WEATHER_SUNNY_BIN);
    widget_set_pos(weather_icon, GUI_SCREEN_CENTER_X - 60, 175);

    widget_text_t *temp = widget_text_create(frm->page_body, 8);
    widget_text_set_font(temp, UI_BUF_0FONT_FONT_NUM_24_BIN);
    widget_text_set_autosize(temp, true);
    widget_set_align_center(temp, true);
    widget_text_set_color(temp, COLOR_WHITE);
    widget_text_set(temp, "26℃");
    widget_set_pos(temp, GUI_SCREEN_CENTER_X, 175);

    //仅保留底部两个图标
    for (u8 i = 0; i < 2; i++) {
        s16 x = GUI_SCREEN_CENTER_X + (i ? 125 : -125);
        s16 y = 300;
        //图标底部背景，75% 不透明度
        widget_icon_t *bg = widget_icon_create(frm->page_body, UI_BUF_HOME_ICON_HOME_BTN_BG_TYPE2_RELEASE_BIN);
        widget_set_pos(bg, x, y);
        widget_set_alpha(bg, 0xC0);

        widget_icon_t *icon = widget_icon_create(frm->page_body, home_btn_icon[2 + i]);
        widget_set_pos(icon, x, y);
    }

    return frm;
#endif
}

#if !TUYA_HOME_LAYOUT_EN
//主页消息处理：刷新本页大时间
bool func_user_home_message(size_msg_t msg)
{
    if (msg == MSG_SYS_1S) {
        func_user_time_view_refresh(&home_time, compo_cb.tm.hour, compo_cb.tm.min,
                                    (compo_cb.tm.sec & 1) == 0);
        return false;
    }
    return false;
}
#endif

//创建带 50% 透明底图的页面图标
void func_user_page_icon_create(compo_form_t *frm, u32 res, s16 x, s16 y)
{
    //图标底部背景，75% 不透明度
    widget_icon_t *bg = widget_icon_create(frm->page_body, UI_BUF_HOME_ICON_HOME_BTN_BG_TYPE2_RELEASE_BIN);
    widget_set_pos(bg, x, y);
    widget_set_alpha(bg, 0xC0);

    widget_icon_t *icon = widget_icon_create(frm->page_body, res);
    widget_set_pos(icon, x, y);
}
