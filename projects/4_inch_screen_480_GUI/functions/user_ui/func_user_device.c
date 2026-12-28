#include "include.h"
#include "func_user_home.h"
#include "func_user_chrome.h"
#include "func_user_device.h"
#if TUYA_HOME_LAYOUT_EN
#include "Tuya_System_layout/tuya_device_layout.h"
#endif

#if !TUYA_HOME_LAYOUT_EN
//设备页图标
static const u32 device_icon[4] = {
    UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_READ_BIN,
};
#endif

//创建设备窗体：共用主页背景与导航栏
compo_form_t *func_user_device_form_create(void)
{
#if TUYA_HOME_LAYOUT_EN
    return tuya_device_form_create();
#else
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_DEVICE);

    //设备页占位内容：2x2 图标（上下各两个）
    for (u8 i = 0; i < 4; i++) {
        s16 x = GUI_SCREEN_CENTER_X + ((i & 1) ? USER_PAGE_ICON_DX : -USER_PAGE_ICON_DX);
        s16 y = (i < 2) ? USER_PAGE_ICON_Y_TOP : USER_PAGE_ICON_Y_BOT;
        func_user_page_icon_create(frm, device_icon[i], x, y);
    }

    return frm;
#endif
}
