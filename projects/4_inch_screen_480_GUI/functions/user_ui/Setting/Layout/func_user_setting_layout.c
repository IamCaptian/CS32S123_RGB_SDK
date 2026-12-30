#include "include.h"
#include "func.h"
#include "func_user_setting_layout.h"
#include "func_user_setting_layout_bar.h"
#include "func_user_setting_layout_nobar.h"

//布局页面布局参数
#define LAYOUT_LIST_TOP         96                              //列表首行上边距
#define LAYOUT_ROW_W            432                             //列表项宽度(与背景图等宽)
#define LAYOUT_ROW_H            72                              //列表项高度(与背景图等高)
#define LAYOUT_ROW_GAP          12                              //列表项间距
#define LAYOUT_ROW_STRIDE       (LAYOUT_ROW_H + LAYOUT_ROW_GAP)
#define LAYOUT_ROW_LEFT         (GUI_SCREEN_CENTER_X - LAYOUT_ROW_W / 2)
#define LAYOUT_ROW_TEXT_PAD     24                              //文字距列表项左边缘间距
#define LAYOUT_BACK_ICON_SIZE   48                              //左上角返回图标尺寸
#define LAYOUT_BACK_ICON_MARGIN 16                              //返回图标距上/左边缘间距
#define LAYOUT_BACK_ICON_CX     (LAYOUT_BACK_ICON_MARGIN + LAYOUT_BACK_ICON_SIZE / 2)
#define LAYOUT_BACK_ICON_CY     (LAYOUT_BACK_ICON_MARGIN + LAYOUT_BACK_ICON_SIZE / 2)

//列表项定义
typedef struct {
    const char *name;                                           //显示文字
    void (*open)(void);                                         //点击进入的预览页面
} layout_item_t;

static const layout_item_t tbl_layout_item[] = {
    {"带导航栏", func_user_setting_layout_bar_open},
    {"不带导航栏", func_user_setting_layout_nobar_open},
};
#define LAYOUT_ITEM_CNT         ((int)(sizeof(tbl_layout_item) / sizeof(tbl_layout_item[0])))

typedef struct {
    compo_form_t *frm;
} user_setting_layout_t;

//创建左对齐文字控件：left 为文字左边缘，cy 为文字中心 Y
static widget_text_t *layout_text_create_left(widget_page_t *parent, const char *text, s16 left, s16 cy)
{
    widget_text_t *txt = widget_text_create(parent, 16);
    widget_text_set_font(txt, UI_BUF_0FONT_FONT_CH_18_BIN);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set(txt, text);
    area_t area = widget_text_get_area(txt);
    widget_set_pos(txt, left + area.wid / 2, cy);
    return txt;
}

//创建单个列表项：背景图 + 文字（无左侧图标）
static void layout_row_create(user_setting_layout_t *pg, int idx, s16 cy)
{
    //行背景图（不透明）
    widget_image_t *bg = widget_image_create(pg->frm->page_body, UI_BUF_SETTING_ICON_SET_LIST_ARROW_BG_IMG_BIN);
    widget_set_pos(bg, GUI_SCREEN_CENTER_X, cy);

    //标题文字
    layout_text_create_left(pg->frm->page_body, tbl_layout_item[idx].name, LAYOUT_ROW_LEFT + LAYOUT_ROW_TEXT_PAD, cy);
}

//创建布局页面窗体：纯黑背景 + 列表 + 左上角返回图标
static compo_form_t *func_user_setting_layout_form_create(user_setting_layout_t *pg)
{
    compo_form_t *frm = compo_form_create(true);
    if (frm == NULL) {
        return NULL;
    }
    pg->frm = frm;

    //纯黑背景
    compo_shape_t *bg = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(bg, COLOR_BLACK);
    compo_shape_set_location(bg, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);

    //列表项
    for (int i = 0; i < LAYOUT_ITEM_CNT; i++) {
        s16 cy = LAYOUT_LIST_TOP + LAYOUT_ROW_H / 2 + i * LAYOUT_ROW_STRIDE;
        layout_row_create(pg, i, cy);
    }

    //左上角返回图标
    widget_icon_t *back_icon = widget_icon_create(frm->page_body, UI_BUF_SETTING_ICON_SET_BACK_ICON_BIN);
    widget_set_pos(back_icon, LAYOUT_BACK_ICON_CX, LAYOUT_BACK_ICON_CY);

    return frm;
}

//布局页面主流程
void func_user_setting_layout_open(void)
{
    void (*open_page)(void) = NULL;

    while (true) {
        user_setting_layout_t pg = {0};
        compo_form_t *frm = func_user_setting_layout_form_create(&pg);
        if (frm == NULL) {
            return;
        }
        func_process();

        bool show = true;
        while (show) {
            size_msg_t msg = msg_dequeue();
            switch (msg) {
            case MSG_CTP_CLICK: {
                point_t pt = ctp_get_sxy();
                if (pt.x >= LAYOUT_BACK_ICON_CX - LAYOUT_BACK_ICON_SIZE / 2 &&
                    pt.x <= LAYOUT_BACK_ICON_CX + LAYOUT_BACK_ICON_SIZE / 2 &&
                    pt.y >= LAYOUT_BACK_ICON_CY - LAYOUT_BACK_ICON_SIZE / 2 &&
                    pt.y <= LAYOUT_BACK_ICON_CY + LAYOUT_BACK_ICON_SIZE / 2) {
                    //点击左上角返回图标退出
                    show = false;
                } else if (pt.x >= LAYOUT_ROW_LEFT && pt.x <= LAYOUT_ROW_LEFT + LAYOUT_ROW_W) {
                    //列表项点击
                    s32 y = pt.y - LAYOUT_LIST_TOP;
                    if (y >= 0) {
                        int idx = y / LAYOUT_ROW_STRIDE;
                        if (idx < LAYOUT_ITEM_CNT && y % LAYOUT_ROW_STRIDE < LAYOUT_ROW_H) {
                            open_page = tbl_layout_item[idx].open;
                            show = false;
                        }
                    }
                }
                break;
            }

            case MSG_CTP_SHORT_RIGHT:
            case KU_BACK:
                show = false;
                break;

            //列表页内忽略其他切页手势
            case MSG_CTP_SHORT_LEFT:
            case MSG_QDEC_FORWARD:
            case MSG_QDEC_BACKWARD:
                break;

            default:
                func_message(msg);
                break;
            }
            func_process();
        }

        compo_form_destroy(frm);
        func_process();

        if (open_page == NULL) {
            return;
        }
        //打开预览页面，返回后重建布局页面（form 池仅支持两级共存）
        open_page();
        open_page = NULL;
        func_process();
    }
}
