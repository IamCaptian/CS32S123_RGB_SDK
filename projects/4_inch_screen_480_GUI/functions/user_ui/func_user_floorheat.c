#include "include.h"
#include "func_user_chrome.h"
#include "func_user_floorheat.h"

//---------------- 地暖页静态布局参数 ----------------
//背景图宽 432：BAR 档(显示导航栏)高 344，NOBAR 档(隐藏导航栏)高 404
#define FLOORHEAT_BG_H_BAR              344
#define FLOORHEAT_BG_H_NOBAR            404
#define FLOORHEAT_NAVBAR_H              64      //与公共页面框架底部导航栏高度一致
//模式底图(160x122)居中，半高 61 用于温度叠压定位
#define FLOORHEAT_MODE_BG_HALF          30
#define FLOORHEAT_POWER_DX              174     //电源按钮中心相对屏幕中心 X
#define FLOORHEAT_POWER_TOP_OFFSET      52      //电源按钮中心相对背景顶部偏移
//左上角页面标题：地暖
#define FLOORHEAT_TITLE_X               70      //标题中心 X(左侧留白 16 + 半宽 28)
#define FLOORHEAT_TITLE_TOP_OFFSET      40      //标题中心距背景顶部偏移
//模式底图上方并排文字：制冷 / 低风
#define FLOORHEAT_MODE_LABEL_CY_OFFSET  (-79)   //并排文字中心相对底图中心偏移
#define FLOORHEAT_MODE_LABEL_DX         40      //并排文字中心相对屏幕中心 X 偏移
//主温度：上沿压住模式底图下沿一半(温度中心落在底图下沿，上半个温度叠在底图上)
#define FLOORHEAT_VALUE_CY_OFFSET       FLOORHEAT_MODE_BG_HALF
#define FLOORHEAT_VALUE_DX              (-10)   //主数值中心相对屏幕中心 X
#define FLOORHEAT_UNIT_DX               62      //单位中心相对屏幕中心 X
#define FLOORHEAT_UNIT_CY_OFFSET        14      //单位中心相对主数值中心偏移
//底部横向操作区：模式 / 风速 / 温度减 / 温度加
#define FLOORHEAT_ROW_BOTTOM_OFFSET     76      //操作区中心距内容区底边(屏幕底或导航栏顶)：图标半高 20 + 留白 36
#define FLOORHEAT_BOTTOM_STEP           100     //底部并排图标中心间距

//地暖页居中文本控件创建
static widget_text_t *floorheat_text_create(widget_page_t *parent, u32 font, const char *text, s16 x, s16 y)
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

//地暖页居中图标控件创建
static widget_icon_t *floorheat_icon_create(widget_page_t *parent, u32 res, s16 x, s16 y)
{
    widget_icon_t *icon = widget_icon_create(parent, res);
    widget_set_pos(icon, x, y);
    return icon;
}

//创建用户地暖窗体：制冷 22℃ 低风，纯静态展示
compo_form_t *func_user_floorheat_form_create(void)
{
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_FLOORHEAT);

    //导航栏是否显示跟随主页档位，背景图与内容区中心随之切换
    bool has_navbar = func_user_page_navbar_is_visible();
    s16 area_bottom = has_navbar ? (GUI_SCREEN_HEIGHT - FLOORHEAT_NAVBAR_H) : GUI_SCREEN_HEIGHT;
    s16 bg_cy = has_navbar ? area_bottom / 2 : GUI_SCREEN_CENTER_Y;
    s16 bg_top = bg_cy - (has_navbar ? FLOORHEAT_BG_H_BAR : FLOORHEAT_BG_H_NOBAR) / 2;

    //背景图：BAR/NOBAR 两张底图按导航栏显隐切换
    floorheat_icon_create(frm->page_body,
                          has_navbar ? UI_BUF_AC_ICON_HVAC_BG_IMG_BAR_BIN : UI_BUF_AC_ICON_HVAC_BG_IMG_NOBAR_BIN,
                          GUI_SCREEN_CENTER_X, bg_cy);

    //左上角页面标题：地暖
    floorheat_text_create(frm->page_body, UI_BUF_0FONT_HVAC_TITLE_FONT_28_BIN, "地暖",
                          FLOORHEAT_TITLE_X, bg_top + FLOORHEAT_TITLE_TOP_OFFSET);

    //电源按钮：背景区右上角
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_HVAC_FUN_ON_BIN,
                          GUI_SCREEN_CENTER_X + FLOORHEAT_POWER_DX, bg_top + FLOORHEAT_POWER_TOP_OFFSET);

    //模式底图上方并排文字：制冷 / 低风
    floorheat_text_create(frm->page_body, UI_BUF_0FONT_HVAC_MODEFAN_FONT_18_BIN, "制冷",
                          GUI_SCREEN_CENTER_X - FLOORHEAT_MODE_LABEL_DX, bg_cy + FLOORHEAT_MODE_LABEL_CY_OFFSET);
    floorheat_text_create(frm->page_body, UI_BUF_0FONT_HVAC_MODEFAN_FONT_18_BIN, "低风",
                          GUI_SCREEN_CENTER_X + FLOORHEAT_MODE_LABEL_DX, bg_cy + FLOORHEAT_MODE_LABEL_CY_OFFSET);

    //模式底图(160x122)居中
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_MODE_BG_IMG_COLD_BIN, GUI_SCREEN_CENTER_X, bg_cy);

    //主温度：上沿压住模式底图下沿一半
    s16 value_cy = bg_cy + FLOORHEAT_VALUE_CY_OFFSET;
    floorheat_text_create(frm->page_body, UI_BUF_0FONT_HVAC_TEMP_FONT_90_5_BIN, "22",
                          GUI_SCREEN_CENTER_X + FLOORHEAT_VALUE_DX, value_cy);

    //底部横向操作区：模式 / 风速 / 温度减 / 温度加 四图标并排
    s16 row_cy = area_bottom - FLOORHEAT_ROW_BOTTOM_OFFSET;
    s16 row_x0 = GUI_SCREEN_CENTER_X - FLOORHEAT_BOTTOM_STEP * 3 / 2;
    //四图标公共背景条(置于图标之后先绘制，位于下层)
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_HVAC_BTN_BG_IMG_BIN,
                          GUI_SCREEN_CENTER_X, row_cy);
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_MODE_ICON_COLD_BIN, row_x0, row_cy);
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_FAN_ICON_LOW_BIN,
                          row_x0 + FLOORHEAT_BOTTOM_STEP, row_cy);
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_FUN_ICON_SUB_BIN,
                          row_x0 + FLOORHEAT_BOTTOM_STEP * 2, row_cy);
    floorheat_icon_create(frm->page_body, UI_BUF_AC_ICON_AC_FUN_ICON_ADD_BIN,
                          row_x0 + FLOORHEAT_BOTTOM_STEP * 3, row_cy);

    return frm;
}
