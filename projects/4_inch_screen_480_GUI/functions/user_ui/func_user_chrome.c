#include "include.h"
#include "func.h"
#include "func_user_chrome.h"
#include "func_user_time.h"
#include "func_user_dropdown.h"
#if TUYA_HOME_LAYOUT_EN
#include "Tuya_System_layout/tuya_layout_manage.h"
#include "Tuya_System_layout/tuya_home_layout.h"
#endif

//---------------- 公共页面布局参数 ----------------
#define NAVBAR_BAR_W            432
#define NAVBAR_BAR_H            64
#define NAVBAR_BAR_LEFT         (GUI_SCREEN_CENTER_X - NAVBAR_BAR_W / 2)
#define NAVBAR_BAR_RIGHT        (NAVBAR_BAR_LEFT + NAVBAR_BAR_W)
#define NAVBAR_BAR_TOP          (GUI_SCREEN_HEIGHT - NAVBAR_BAR_H)
#define NAVBAR_BAR_CY           (GUI_SCREEN_HEIGHT - NAVBAR_BAR_H / 2)     //底部对齐
#define TAB_ICON_STEP           (NAVBAR_BAR_W / USER_PAGE_CNT)
#define TAB_ICON_X(i)           (NAVBAR_BAR_LEFT + TAB_ICON_STEP / 2 + (i) * TAB_ICON_STEP)
#define TOP_TIME_CY             18                  //顶部小时间中心 Y
#define TOP_TIME_FONT           UI_BUF_0FONT_TOP_TIME_FONT_17_BIN     //顶部小时间字体

//页间滑动动画参数
#define PAGE_SLIDE_TICK_MS      18
#define PAGE_SLIDE_STEP         (GUI_SCREEN_WIDTH / 12)

//拖动切页判定参数
#define PAGE_DRAG_SWITCH        (GUI_SCREEN_WIDTH / 4)      //拖动距离阈值
#define PAGE_DRAG_FLICK         20                          //抬手甩动阈值(px/采样)

//底部导航图标：未选中 / 选中（顺序：主页、设备、空调、新风、地暖）
static const u32 home_tab_unsel[USER_PAGE_CNT] = {
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_HOME_UNSEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_DEV_UNSEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_AC_UNSEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_FR_UNSEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_SC_UNSEL_BIN,      //地暖图标占位：暂用场景图标
};
static const u32 home_tab_sel[USER_PAGE_CNT] = {
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_HOME_SEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_DEV_SEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_AC_SEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_FR_SEL_BIN,
    UI_BUF_NAVIGATION_BAR_ICON_NAVBAR_SC_SEL_BIN,        //地暖图标占位：暂用场景图标
};

//页签索引对应的功能号
static const u8 user_page_func[USER_PAGE_CNT] = {
    FUNC_CLOCK,         //主页
    FUNC_HEARTRATE,     //设备
    FUNC_SLEEP,         //空调
    FUNC_ALTITUDE,      //新风
    FUNC_ACTIVITY,      //地暖(沿用原活动记录任务号)
};

//最近创建的公共页面框架控件（用于滑动转场时隐藏/恢复目标页 chrome）
typedef struct {
    compo_form_t *frm;
    widget_icon_t *bar;
    widget_icon_t *tabs[USER_PAGE_CNT];
    bool navbar_visible;                //当前窗体导航栏应显示(BAR 档位)还是隐藏(NOBAR 档位)
    user_time_view_t time_small;
} user_page_chrome_t;

static user_page_chrome_t user_page_chrome;

static void user_page_chrome_visible(bool visible)
{
    bool navbar_visible = visible && user_page_chrome.navbar_visible;

    if (user_page_chrome.frm) {
        widget_set_visible(user_page_chrome.frm->icon, visible);
    }
    if (user_page_chrome.bar) {
        widget_set_visible(user_page_chrome.bar, navbar_visible);
    }
    for (u8 i = 0; i < USER_PAGE_CNT; i++) {
        if (user_page_chrome.tabs[i]) {
            widget_set_visible(user_page_chrome.tabs[i], navbar_visible);
        }
    }
    if (user_page_chrome.time_small.hour) {
        widget_set_visible(user_page_chrome.time_small.hour, visible);
    }
    if (user_page_chrome.time_small.colon) {
        widget_set_visible(user_page_chrome.time_small.colon, visible);
    }
    if (user_page_chrome.time_small.min) {
        widget_set_visible(user_page_chrome.time_small.min, visible);
    }
}

//显示/隐藏公共底部导航栏(背景条 + 页签图标)，不影响顶部小时间
void func_user_page_navbar_set_visible(bool visible)
{
    user_page_chrome.navbar_visible = visible;
    if (user_page_chrome.bar) {
        widget_set_visible(user_page_chrome.bar, visible);
    }
    for (u8 i = 0; i < USER_PAGE_CNT; i++) {
        if (user_page_chrome.tabs[i]) {
            widget_set_visible(user_page_chrome.tabs[i], visible);
        }
    }
}

//查询当前公共页面框架导航栏是否处于显示状态(页面可据此选择对应底图)
bool func_user_page_navbar_is_visible(void)
{
    return user_page_chrome.navbar_visible;
}

//带左右滑动动画切换页面：背景保持不动，仅 page_body 内容滑动
static void func_user_page_slide_to(u8 active_idx, u8 target_idx)
{
    u8 sta = user_page_func[target_idx];

    compo_form_t *frm_cur = func_cb.frm_main;
    user_page_chrome_t chrome_cur = user_page_chrome;   //预览窗体销毁后恢复当前页句柄
#if TUYA_HOME_LAYOUT_EN
    tuya_layout_view_state_t view_cur;                  //预览窗体销毁后恢复当前页键控件池
    tuya_layout_view_state_save(&view_cur);
#endif
    func_user_time_register_enable(false);      //预览窗体不覆盖当前页的时间控件句柄
    compo_form_t *frm_new = func_create_form(sta);
    func_user_time_register_enable(true);
    if (frm_cur == NULL || frm_new == NULL) {
        user_page_chrome = chrome_cur;
#if TUYA_HOME_LAYOUT_EN
        tuya_layout_view_state_restore(&view_cur);
#endif
        func_cb.sta = sta;
        return;
    }

    bool to_left = target_idx > active_idx;

    //目标页先只显示内容，背景和导航栏由当前页保持静止
    user_page_chrome_visible(false);
    widget_page_set_client(frm_new->page_body, to_left ? GUI_SCREEN_WIDTH : -GUI_SCREEN_WIDTH, 0);
    widget_page_set_client(frm_cur->page_body, 0, 0);

    s16 offset = 0;
    u32 tick = tick_get();
    while (offset < GUI_SCREEN_WIDTH) {
        if (!tick_check_expire(tick, PAGE_SLIDE_TICK_MS)) {
            func_process();
            continue;
        }
        tick = tick_get();
        offset += PAGE_SLIDE_STEP;
        if (offset > GUI_SCREEN_WIDTH) {
            offset = GUI_SCREEN_WIDTH;
        }

        if (to_left) {
            widget_page_set_client(frm_cur->page_body, -offset, 0);
            widget_page_set_client(frm_new->page_body, GUI_SCREEN_WIDTH - offset, 0);
        } else {
            widget_page_set_client(frm_cur->page_body, offset, 0);
            widget_page_set_client(frm_new->page_body, -GUI_SCREEN_WIDTH + offset, 0);
        }
        func_process();
    }

    //目标页滑到位后恢复背景和导航栏（与当前页相同，不产生跳变）
    user_page_chrome_visible(true);
    func_process();

    compo_form_destroy(frm_new);
    user_page_chrome = chrome_cur;
#if TUYA_HOME_LAYOUT_EN
    tuya_layout_view_state_restore(&view_cur);
#endif
    func_cb.sta = sta;
}

static void func_user_page_switch(u8 active_idx, u8 target_idx)
{
    if (target_idx >= USER_PAGE_CNT || active_idx >= USER_PAGE_CNT || target_idx == active_idx) {
        return;
    }
    func_user_page_slide_to(active_idx, target_idx);
}

//跟手拖动切页：内容随手指实时移动，抬手后按距离/甩动决定切页或回弹
static void func_user_page_drag_to(u8 active_idx, u8 target_idx)
{
    if (target_idx >= USER_PAGE_CNT || active_idx >= USER_PAGE_CNT || target_idx == active_idx) {
        return;
    }

    u8 sta = user_page_func[target_idx];
    compo_form_t *frm_cur = func_cb.frm_main;
    user_page_chrome_t chrome_cur = user_page_chrome;   //预览窗体销毁后恢复当前页句柄
#if TUYA_HOME_LAYOUT_EN
    tuya_layout_view_state_t view_cur;                  //预览窗体销毁后恢复当前页键控件池
    tuya_layout_view_state_save(&view_cur);
#endif
    func_user_time_register_enable(false);      //预览窗体不覆盖当前页的时间控件句柄
    compo_form_t *frm_new = func_create_form(sta);
    func_user_time_register_enable(true);
    if (frm_cur == NULL || frm_new == NULL) {
        user_page_chrome = chrome_cur;
#if TUYA_HOME_LAYOUT_EN
        tuya_layout_view_state_restore(&view_cur);
#endif
        func_cb.sta = sta;
        return;
    }

    bool to_left = target_idx > active_idx;

    //目标页先只显示内容，背景和导航栏由当前页保持静止
    user_page_chrome_visible(false);
    widget_page_set_client(frm_cur->page_body, 0, 0);
    widget_page_set_client(frm_new->page_body, to_left ? GUI_SCREEN_WIDTH : -GUI_SCREEN_WIDTH, 0);
    func_process();

    //跟手阶段：实时读取触摸偏移
    s32 offset = 0;
    s32 dx, dy;
    while (ctp_get_dxy(&dx, &dy)) {
        offset = to_left ? -dx : dx;
        offset = MAX(0, MIN(GUI_SCREEN_WIDTH, offset));
        if (to_left) {
            widget_page_set_client(frm_cur->page_body, -offset, 0);
            widget_page_set_client(frm_new->page_body, GUI_SCREEN_WIDTH - offset, 0);
        } else {
            widget_page_set_client(frm_cur->page_body, offset, 0);
            widget_page_set_client(frm_new->page_body, -GUI_SCREEN_WIDTH + offset, 0);
        }
        func_process();
    }

    //抬手：拖动距离足够或甩动速度足够则切到目标页，否则回弹
    point_t last_dxy = ctp_get_last_dxy();
    s16 flick = to_left ? -last_dxy.x : last_dxy.x;
    bool to_target = (offset >= PAGE_DRAG_SWITCH) || (flick >= PAGE_DRAG_FLICK);

    //剩余位移动画
    s32 dest = to_target ? GUI_SCREEN_WIDTH : 0;
    u32 tick = tick_get();
    while (offset != dest) {
        if (!tick_check_expire(tick, PAGE_SLIDE_TICK_MS)) {
            func_process();
            continue;
        }
        tick = tick_get();
        if (offset < dest) {
            offset += PAGE_SLIDE_STEP;
            if (offset > dest) {
                offset = dest;
            }
        } else {
            offset -= PAGE_SLIDE_STEP;
            if (offset < dest) {
                offset = dest;
            }
        }
        if (to_left) {
            widget_page_set_client(frm_cur->page_body, -offset, 0);
            widget_page_set_client(frm_new->page_body, GUI_SCREEN_WIDTH - offset, 0);
        } else {
            widget_page_set_client(frm_cur->page_body, offset, 0);
            widget_page_set_client(frm_new->page_body, -GUI_SCREEN_WIDTH + offset, 0);
        }
        func_process();
    }

    if (to_target) {
        //目标页滑到位后恢复背景和导航栏（与当前页相同，不产生跳变）
        user_page_chrome_visible(true);
        func_process();
        compo_form_destroy(frm_new);
        user_page_chrome = chrome_cur;
#if TUYA_HOME_LAYOUT_EN
        tuya_layout_view_state_restore(&view_cur);
#endif
        func_cb.sta = sta;
    } else {
        //回弹回当前页
        widget_page_set_client(frm_cur->page_body, 0, 0);
        user_page_chrome_visible(true);
        func_process();
        compo_form_destroy(frm_new);
        user_page_chrome = chrome_cur;
#if TUYA_HOME_LAYOUT_EN
        tuya_layout_view_state_restore(&view_cur);
#endif
    }
}

//处理公共导航栏点击/滑动切页
bool func_user_page_message(u8 active_idx, size_msg_t msg)
{
    switch (msg) {
    case MSG_CTP_CLICK: {
        //导航栏未显示时不响应底部页签点击
        if (!user_page_chrome.navbar_visible) {
            return false;
        }
        point_t pt = ctp_get_sxy();
        if (pt.y < NAVBAR_BAR_TOP || pt.y >= GUI_SCREEN_HEIGHT) {
            return false;
        }
        if (pt.x < NAVBAR_BAR_LEFT || pt.x >= NAVBAR_BAR_RIGHT) {
            return false;
        }

        u8 idx = (u8)((pt.x - NAVBAR_BAR_LEFT) / TAB_ICON_STEP);
        if (idx < USER_PAGE_CNT) {
            func_user_page_switch(active_idx, idx);
        }
        return true;
    }

    case MSG_CTP_SHORT_LEFT:
        if (active_idx + 1 < USER_PAGE_CNT) {
            func_user_page_drag_to(active_idx, active_idx + 1);
        }
        return true;

    case MSG_CTP_SHORT_RIGHT:
        if (active_idx > 0) {
            func_user_page_drag_to(active_idx, active_idx - 1);
        }
        return true;

    case MSG_CTP_SHORT_DOWN:
        func_user_dropdown_open();
        return true;

    case MSG_QDEC_FORWARD:
        if (active_idx + 1 < USER_PAGE_CNT) {
            func_user_page_switch(active_idx, active_idx + 1);
        }
        return true;

    case MSG_QDEC_BACKWARD:
        if (active_idx > 0) {
            func_user_page_switch(active_idx, active_idx - 1);
        }
        return true;

    default:
        return false;
    }
}

//创建用户页面窗体：固定背景 + 固定导航栏
compo_form_t *func_user_page_form_create(u8 active_idx)
{
    if (active_idx >= USER_PAGE_CNT) {
        active_idx = USER_PAGE_HOME;
    }

    compo_form_t *frm = compo_form_create(true);

    //1) 固定背景：全屏背景图，放在窗体最外层 page
    compo_form_set_bg(frm, UI_BUF_WALLPAPER_HOME_BG_IMG_BIN);

    //2) 固定导航栏：背景条 + 5 个页签图标（也在最外层 page）
    //默认显隐跟随主页当前档位(BAR/NOBAR)，主页/设备页可在创建后按各自档位覆盖
    bool navbar_visible = true;
#if TUYA_HOME_LAYOUT_EN
    navbar_visible = tuya_home_layout_navbar_enabled();
#endif

    widget_icon_t *bar = widget_icon_create(frm->page, UI_BUF_XIAOMI_BAR_DEFAULE_NAVBAR_BG_IMG_BIN);
    widget_set_pos(bar, GUI_SCREEN_CENTER_X, NAVBAR_BAR_CY);
    widget_set_alpha(bar, 0x80);        //50% 透明度
    widget_set_visible(bar, navbar_visible);

    widget_icon_t *tabs[USER_PAGE_CNT];
    for (u8 i = 0; i < USER_PAGE_CNT; i++) {
        tabs[i] = widget_icon_create(frm->page,
                                     (i == active_idx) ? home_tab_sel[i] : home_tab_unsel[i]);
        widget_set_pos(tabs[i], TAB_ICON_X(i), NAVBAR_BAR_CY);
        widget_set_visible(tabs[i], navbar_visible);
    }

    //顶部正中心小时间（同时注册到全局时间控件）
    func_user_time_top_create(&user_page_chrome.time_small, frm->page, TOP_TIME_FONT, TOP_TIME_CY);

    //记录公共框架控件，供滑动转场时控制目标页 chrome 显隐
    user_page_chrome.frm = frm;
    user_page_chrome.bar = bar;
    user_page_chrome.navbar_visible = navbar_visible;
    memcpy(user_page_chrome.tabs, tabs, sizeof(tabs));

    return frm;
}
