#include "include.h"
#include "func_user_chrome.h"
#include "func_user_fresh.h"

//---------------- 新风页静态布局参数 ----------------
//背景图宽 432：BAR 档(显示导航栏)高 344，NOBAR 档(隐藏导航栏)高 404
#define FRESH_BG_H_BAR              344
#define FRESH_BG_H_NOBAR            404
#define FRESH_NAVBAR_H              64      //与公共页面框架底部导航栏高度一致
//模式底图(160x122)居中，半高 61 用于温度叠压定位
#define FRESH_MODE_BG_HALF          61
#define FRESH_POWER_DX              174     //电源按钮中心相对屏幕中心 X
#define FRESH_POWER_TOP_OFFSET      52      //电源按钮中心相对背景顶部偏移
//模式底图内部：图标/文字放上半区，避让下方叠压的大温度
#define FRESH_MODE_ICON_CY_OFFSET   (-32)   //模式图标中心相对底图中心偏移
#define FRESH_MODE_TEXT_CY_OFFSET   4       //模式文字中心相对底图中心偏移
//主温度：上沿压住模式底图下沿一半(温度中心落在底图下沿，上半个温度叠在底图上)
#define FRESH_VALUE_CY_OFFSET       FRESH_MODE_BG_HALF
#define FRESH_VALUE_DX              (-20)   //主数值中心相对屏幕中心 X
#define FRESH_UNIT_DX               62      //单位中心相对屏幕中心 X
#define FRESH_UNIT_CY_OFFSET        14      //单位中心相对主数值中心偏移
//底部横向操作区：新风页仅风速居中
#define FRESH_ROW_BOTTOM_OFFSET     56      //操作区中心距内容区底边(屏幕底或导航栏顶)：图标半高 20 + 留白 36
#define FRESH_ROW_TEXT_GAP          30      //风速图标与风速文字中心间距

//新风页居中文本控件创建
static widget_text_t *fresh_text_create(widget_page_t *parent, u32 font, const char *text, s16 x, s16 y)
{
    widget_text_t *txt = widget_text_create(parent, 16);
    widget_text_set_font(txt, font);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set(txt, text);
    widget_set_pos(txt, x, y);
    return txt;
}

//新风页居中图标控件创建
static widget_icon_t *fresh_icon_create(widget_page_t *parent, u32 res, s16 x, s16 y)
{
    widget_icon_t *icon = widget_icon_create(parent, res);
    widget_set_pos(icon, x, y);
    return icon;
}

//创建用户新风窗体：送风 24℃ 低风，纯静态展示
compo_form_t *func_user_fresh_form_create(void)
{
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_FRESH);

    //导航栏是否显示跟随主页档位，背景图与内容区中心随之切换
    bool has_navbar = func_user_page_navbar_is_visible();
    s16 area_bottom = has_navbar ? (GUI_SCREEN_HEIGHT - FRESH_NAVBAR_H) : GUI_SCREEN_HEIGHT;
    s16 bg_cy = has_navbar ? area_bottom / 2 : GUI_SCREEN_CENTER_Y;
    s16 bg_top = bg_cy - (has_navbar ? FRESH_BG_H_BAR : FRESH_BG_H_NOBAR) / 2;

    //背景图：BAR/NOBAR 两张底图按导航栏显隐切换
    fresh_icon_create(frm->page_body,
                      has_navbar ? UI_BUF_AC_ICON_HVAC_BG_IMG_BAR_BIN : UI_BUF_AC_ICON_HVAC_BG_IMG_NOBAR_BIN,
                      GUI_SCREEN_CENTER_X, bg_cy);

    //电源按钮：背景区右上角
    fresh_icon_create(frm->page_body, UI_BUF_AC_ICON_HVAC_FUN_ON_BIN,
                      GUI_SCREEN_CENTER_X + FRESH_POWER_DX, bg_top + FRESH_POWER_TOP_OFFSET);

    //模式底图(160x122)居中 + 模式图标/文字(底图上半区)
    fresh_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_MODE_BG_IMG_FAN_BIN, GUI_SCREEN_CENTER_X, bg_cy);
    fresh_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_MODE_ICON_FAN_BIN,
                      GUI_SCREEN_CENTER_X, bg_cy + FRESH_MODE_ICON_CY_OFFSET);
    fresh_text_create(frm->page_body, UI_BUF_0FONT_FONT_CH_18_BIN, "送风",
                      GUI_SCREEN_CENTER_X, bg_cy + FRESH_MODE_TEXT_CY_OFFSET);

    //主温度：上沿压住模式底图下沿一半
    s16 value_cy = bg_cy + FRESH_VALUE_CY_OFFSET;
    fresh_text_create(frm->page_body, UI_BUF_0FONT_FONT_NUM_72_BIN, "24",
                      GUI_SCREEN_CENTER_X + FRESH_VALUE_DX, value_cy);
    fresh_text_create(frm->page_body, UI_BUF_0FONT_FONT_NUM_38_BIN, "℃",
                      GUI_SCREEN_CENTER_X + FRESH_UNIT_DX, value_cy + FRESH_UNIT_CY_OFFSET);

    //底部横向操作区：风速
    s16 row_cy = area_bottom - FRESH_ROW_BOTTOM_OFFSET;
    fresh_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_FAN_ICON_LOW_BIN, GUI_SCREEN_CENTER_X, row_cy);
    fresh_text_create(frm->page_body, UI_BUF_0FONT_FONT_CH_18_BIN, "低风",
                      GUI_SCREEN_CENTER_X, row_cy + FRESH_ROW_TEXT_GAP);

    return frm;
}
