#include "include.h"
#include "func_user_home.h"

//---------------- 主页布局参数（按实际设计调整） ----------------
#define HOME_PAGE_CNT           4
#define NAVBAR_BAR_W            432
#define NAVBAR_BAR_H            64
#define NAVBAR_BAR_CY           (GUI_SCREEN_HEIGHT - NAVBAR_BAR_H / 2)     //底部对齐
#define TAB_ICON_STEP           (NAVBAR_BAR_W / HOME_PAGE_CNT)
#define TAB_ICON_X(i)           (GUI_SCREEN_CENTER_X - NAVBAR_BAR_W / 2 + TAB_ICON_STEP / 2 + (i) * TAB_ICON_STEP)

//页内按钮布局：2x2 排列（相对页面中心偏移）
#define BTN_GRID_X_OFS          110
#define BTN_GRID_Y_OFS          90
#define BTN_ALPHA               160                 //按钮透明度(0~255)

//底部导航图标：未选中 / 选中（顺序：主页、场景、设备、空调）
static const u32 home_tab_unsel[HOME_PAGE_CNT] = {
    UI_BUF_NAVBAR_HOME_UNSEL_BIN,
    UI_BUF_NAVBAR_SC_UNSEL_BIN,
    UI_BUF_NAVBAR_DEV_UNSEL_BIN,
    UI_BUF_NAVBAR_AC_UNSEL_BIN,
};
static const u32 home_tab_sel[HOME_PAGE_CNT] = {
    UI_BUF_NAVBAR_HOME_SEL_BIN,
    UI_BUF_NAVBAR_SC_SEL_BIN,
    UI_BUF_NAVBAR_DEV_SEL_BIN,
    UI_BUF_NAVBAR_AC_SEL_BIN,
};

static widget_icon_t *home_tab_icon[HOME_PAGE_CNT];

//每页按钮上叠加的图标（按 2x2 顺序）
static const u32 home_btn_icon[4] = {
    UI_BUF_BTN_SC_AWAY_ICON_BIN,
    UI_BUF_BTN_SC_HOME_ICON_BIN,
    UI_BUF_BTN_SC_MOVIE_ICON_BIN,
    UI_BUF_BTN_SC_NIGHT_ICON_BIN,
};

//设置当前页对应的导航栏选中态
void func_user_home_page_set(u8 idx)
{
    if (idx >= HOME_PAGE_CNT) {
        return;
    }

    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        if (home_tab_icon[i]) {
            widget_icon_set(home_tab_icon[i], (i == idx) ? home_tab_sel[i] : home_tab_unsel[i]);
        }
    }
}

//创建用户主页窗体：固定背景 + 固定导航栏 + 4 页可滑动内容
compo_form_t *func_user_home_form_create(void)
{
    compo_form_t *frm = compo_form_create(true);

    //1) 固定背景：放在窗体最外层 page，不随内容滚动
    compo_form_set_bg(frm, UI_BUF_BGIMG_TEX_BIN);

    //2) 固定导航栏：背景条 + 4 个页签图标（也在最外层 page）
    widget_icon_t *bar = widget_icon_create(frm->page, UI_BUF_BGIMG_NAVBAR_BIN);
    widget_set_pos(bar, GUI_SCREEN_CENTER_X, NAVBAR_BAR_CY);

    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        home_tab_icon[i] = widget_icon_create(frm->page, home_tab_unsel[i]);
        widget_set_pos(home_tab_icon[i], TAB_ICON_X(i), NAVBAR_BAR_CY);
    }

    //3) 4 页内容：横向排开放在 page_body 上，随翻页滚动
    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        s16 cx = GUI_SCREEN_CENTER_X + i * GUI_SCREEN_WIDTH;

        //每页 4 个按钮，2x2 排列：底板(带透明度) + 图标
        for (u8 row = 0; row < 2; row++) {
            for (u8 col = 0; col < 2; col++) {
                u8 idx = row * 2 + col;
                s16 bx = cx + (col ? BTN_GRID_X_OFS : -BTN_GRID_X_OFS);
                s16 by = GUI_SCREEN_CENTER_Y + (row ? BTN_GRID_Y_OFS : -BTN_GRID_Y_OFS);

                //按钮底板
                compo_picturebox_t *btn = compo_picturebox_create(frm, UI_BUF_BGIMG_BTN_BIN);
                compo_picturebox_set_pos(btn, bx, by);
                compo_picturebox_set_alpha(btn, BTN_ALPHA);

                //按钮图标（叠在底板上方）
                compo_picturebox_t *icon = compo_picturebox_create(frm, home_btn_icon[idx]);
                compo_picturebox_set_pos(icon, bx, by);
            }
        }
    }

    return frm;
}
