#include "include.h"
#include "func_user_time.h"

//冒号两侧额外间距(像素)，可按需要调整
#define USER_TIME_COLON_GAP     4

//顶部小时间（所有用户页公共）
static user_time_view_t top_time;
static bool user_time_register_en = true;

//按当前文字宽度重新计算时/冒号/分的居中位置
static void func_user_time_view_layout(user_time_view_t *view)
{
    area_t h_area = widget_text_get_area(view->hour);
    area_t c_area = widget_text_get_area(view->colon);
    area_t m_area = widget_text_get_area(view->min);
    s16 gap = USER_TIME_COLON_GAP;
    s16 total = h_area.wid + gap + c_area.wid + gap + m_area.wid;
    s16 left = GUI_SCREEN_CENTER_X - total / 2;
    s16 hour_x = left + h_area.wid / 2;
    s16 colon_x = left + h_area.wid + gap + c_area.wid / 2;
    s16 min_x = left + h_area.wid + gap + c_area.wid + gap + m_area.wid / 2;

    widget_set_pos(view->hour, hour_x, view->y);
    widget_set_pos(view->colon, colon_x, view->y);
    widget_set_pos(view->min, min_x, view->y);
}

//刷新时间控件组：时/分变化才改文字，冒号按闪烁相位显隐
void func_user_time_view_refresh(user_time_view_t *view, u8 hour, u8 min, bool colon_on)
{
    if (view->hour == NULL || view->colon == NULL || view->min == NULL) {
        return;
    }
    if (view->hidden) {
        return;
    }

    bool layout_dirty = false;
    char buf[4];

    if (view->hour_val != hour) {
        view->hour_val = hour;
        snprintf(buf, sizeof(buf), "%02d", hour);
        widget_text_set(view->hour, buf);
        layout_dirty = true;
    }
    if (view->min_val != min) {
        view->min_val = min;
        snprintf(buf, sizeof(buf), "%02d", min);
        widget_text_set(view->min, buf);
        layout_dirty = true;
    }
    if (layout_dirty) {
        func_user_time_view_layout(view);
    }

    //仅闪烁控件跟随相位，其余控件冒号常显
    bool show_colon = view->blink ? colon_on : true;
    if (view->colon_on != show_colon) {
        view->colon_on = show_colon;
        widget_set_visible(view->colon, show_colon);
    }
}

//创建时间控件组并按当前时间初始化（不注册全局，由使用页面自行刷新）
void func_user_time_view_create(user_time_view_t *view, widget_page_t *parent, u32 font, s16 y, bool blink)
{
    memset(view, 0, sizeof(*view));
    view->y = y;
    view->hour_val = 0xff;
    view->min_val = 0xff;
    view->colon_on = true;                       //控件默认可见，初始与实际相位相反时会被切换
    view->blink = blink;

    view->hour = widget_text_create(parent, 2);
    view->colon = widget_text_create(parent, 1);
    view->min = widget_text_create(parent, 2);

    widget_text_t *txts[3] = {view->hour, view->colon, view->min};
    for (u8 i = 0; i < 3; i++) {
        widget_text_set_font(txts[i], font);
        widget_text_set_autosize(txts[i], true);
        widget_set_align_center(txts[i], true);
        widget_text_set_color(txts[i], COLOR_WHITE);
    }
    widget_text_set(view->colon, ":");
    widget_text_set(view->hour, "00");
    widget_text_set(view->min, "00");

    //直接读RTC初始化，避免窗体创建时 compo_cb.tm 尚未刷新导致显示00:00
    tm_t tm = rtc_clock_get();
    func_user_time_view_refresh(view, tm.hour, tm.min, (tm.sec & 1) == 0);
}

//整体显示/隐藏时间控件组
void func_user_time_view_set_visible(user_time_view_t *view, bool visible)
{
    if (view->hour == NULL || view->colon == NULL || view->min == NULL) {
        return;
    }

    view->hidden = !visible;
    widget_set_visible(view->hour, visible);
    widget_set_visible(view->min, visible);
    widget_set_visible(view->colon, visible && (view->blink ? view->colon_on : true));
}

//创建顶部小时间并注册到全局槽位
void func_user_time_top_create(user_time_view_t *view, widget_page_t *parent, u32 font, s16 y)
{
    func_user_time_view_create(view, parent, font, y, false);

    //预览窗体创建期间不覆盖当前页句柄
    if (user_time_register_en) {
        top_time = *view;
    }
}

//刷新顶部小时间（由 MSG_SYS_1S 统一调用）
void func_user_time_refresh(void)
{
    u8 hour = compo_cb.tm.hour;
    u8 min = compo_cb.tm.min;
    bool colon_on = (compo_cb.tm.sec & 1) == 0;

    func_user_time_view_refresh(&top_time, hour, min, colon_on);
}

//清除顶部小时间句柄（页面窗体销毁时调用，避免悬空指针）
void func_user_time_clear(void)
{
    memset(&top_time, 0, sizeof(top_time));
}

//临时窗体（切页预览）创建期间暂停注册，避免覆盖当前页面的句柄
void func_user_time_register_enable(bool enable)
{
    user_time_register_en = enable;
}
