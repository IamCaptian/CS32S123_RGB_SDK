#include "include.h"
#include "func.h"
#include "func_user_setting.h"
#include "Layout/func_user_setting_layout.h"
#include "Bluetooth/func_user_setting_bluetooth.h"
#include "Language/func_user_setting_language.h"

//---------------- 设置页面布局参数 ----------------
#define SETTING_HEADER_H        84                              //顶部标题栏高度
#define SETTING_LIST_TOP        (SETTING_HEADER_H + 12)         //列表首行上边距
#define SETTING_LIST_BOTTOM_PAD 12                              //列表底部留白
#define SETTING_ROW_W           432                             //列表项宽度(与背景图等宽)
#define SETTING_ROW_H           72                              //列表项高度(与背景图等高)
#define SETTING_ROW_GAP         12                              //列表项间距
#define SETTING_ROW_STRIDE      (SETTING_ROW_H + SETTING_ROW_GAP)
#define SETTING_BACK_ICON_SIZE  48                              //左上角返回图标尺寸
#define SETTING_BACK_ICON_MARGIN 16                             //返回图标距左边缘间距
#define SETTING_BACK_ICON_CX    (SETTING_BACK_ICON_MARGIN + SETTING_BACK_ICON_SIZE / 2)
#define SETTING_BACK_ICON_CY    (SETTING_HEADER_H / 2)
#define SETTING_ROW_ICON_SIZE   48                              //列表项图标尺寸(48x48)
#define SETTING_ROW_ICON_PAD    16                              //图标距列表项左边缘间距
#define SETTING_ROW_TEXT_GAP    12                              //文字距图标右边缘间距
#define SETTING_ROW_LEFT        (GUI_SCREEN_CENTER_X - SETTING_ROW_W / 2)
#define SETTING_ROW_ICON_CX     (SETTING_ROW_LEFT + SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE / 2)
#define SETTING_ROW_TEXT_LEFT   (SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE + SETTING_ROW_TEXT_GAP)

//滑动动画参数
#define SETTING_TICK_MS         16
#define SETTING_STEP            24
#define SETTING_FLICK_GAIN      2                               //抬手甩动惯性系数(px/采样)

//列表项定义
typedef struct {
    const char *name;                                           //显示文字
    void (*open)(void);                                         //点击进入的二级页面，NULL 表示暂未实现
} setting_item_t;

static const setting_item_t tbl_setting_item[] = {
    {"主题", NULL},
    {"蓝牙", func_user_setting_bluetooth_open},
    {"日期和时间", NULL},
    {"语言", func_user_setting_language_open},
    {"显示和亮度", NULL},
    {"组网", NULL},
    {"DALI配置", NULL},
    {"布局", func_user_setting_layout_open},
};
#define SETTING_ITEM_CNT        ((int)(sizeof(tbl_setting_item) / sizeof(tbl_setting_item[0])))

//列表可见高度与最大可滚动距离
#define SETTING_VIEW_H          (GUI_SCREEN_HEIGHT - SETTING_LIST_TOP - SETTING_LIST_BOTTOM_PAD)
#define SETTING_CONTENT_H       (SETTING_ITEM_CNT * SETTING_ROW_H + (SETTING_ITEM_CNT - 1) * SETTING_ROW_GAP)
#define SETTING_SCROLL_MAX      ((SETTING_CONTENT_H > SETTING_VIEW_H) ? (SETTING_CONTENT_H - SETTING_VIEW_H) : 0)

typedef struct {
    compo_form_t *frm;
    widget_page_t *list_page;
    s32 scroll;                                         //当前列表滚动偏移
    s32 scroll_max;                                     //列表最大滚动偏移
} user_setting_t;

//创建居中文字控件
static widget_text_t *setting_text_create_center(widget_page_t *parent, const char *text, s16 x, s16 y)
{
    widget_text_t *txt = widget_text_create(parent, 16);
    widget_text_set_font(txt, UI_BUF_0FONT_FONT_CH_18_BIN);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set(txt, text);
    widget_set_pos(txt, x, y);
    return txt;
}

//创建左对齐文字控件：left 为文字左边缘，cy 为文字中心 Y
static widget_text_t *setting_text_create_left(widget_page_t *parent, const char *text, s16 left, s16 cy)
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

//创建单个列表项：背景图 + 图标 + 文字
static void setting_row_create(user_setting_t *st, int idx, s16 cy)
{
    const setting_item_t *item = &tbl_setting_item[idx];

    //行背景图（不透明）
    widget_image_t *bg = widget_image_create(st->list_page, UI_BUF_SETTING_ICON_SET_LIST_ARROW_BG_IMG_BIN);
    widget_set_pos(bg, GUI_SCREEN_CENTER_X, cy);

    //行左侧图标
    widget_icon_t *icon = widget_icon_create(st->list_page, UI_BUF_SETTING_ICON_SET_GENERAL_ICON_BIN);
    widget_set_pos(icon, SETTING_ROW_ICON_CX, cy);

    //标题文字
    setting_text_create_left(st->list_page, item->name, SETTING_ROW_LEFT + SETTING_ROW_TEXT_LEFT, cy);
}

//创建设置页面窗体：顶部标题栏 + 可滚动列表
static compo_form_t *func_user_setting_form_create(user_setting_t *st)
{
    compo_form_t *frm = compo_form_create(true);
    if (frm == NULL) {
        return NULL;
    }
    st->frm = frm;

    //纯黑背景
    compo_shape_t *bg = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(bg, COLOR_BLACK);
    compo_shape_set_location(bg, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);

    //列表页：整体上下平移实现滚动
    widget_page_t *list_page = widget_page_create(frm->page_body);
    widget_set_location(list_page, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);
    st->list_page = list_page;

    //列表项
    for (int i = 0; i < SETTING_ITEM_CNT; i++) {
        s16 cy = SETTING_LIST_TOP + SETTING_ROW_H / 2 + i * SETTING_ROW_STRIDE;
        setting_row_create(st, i, cy);
    }

    //顶部标题栏背景（后创建，覆盖滚动到标题区域的列表项）
    compo_shape_t *header = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(header, COLOR_BLACK);
    compo_shape_set_location(header, GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2, GUI_SCREEN_WIDTH, SETTING_HEADER_H);

    //标题文字
    setting_text_create_center(frm->page_body, "设置", GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2);

    //左上角返回图标
    widget_icon_t *back_icon = widget_icon_create(frm->page_body, UI_BUF_SETTING_ICON_SET_BACK_ICON_BIN);
    widget_set_pos(back_icon, SETTING_BACK_ICON_CX, SETTING_BACK_ICON_CY);

    st->scroll = 0;
    st->scroll_max = SETTING_SCROLL_MAX;
    return frm;
}

//按滚动偏移刷新列表位置
static void func_user_setting_apply(user_setting_t *st)
{
    st->scroll = MAX(0, MIN(st->scroll_max, st->scroll));
    widget_page_set_client(st->list_page, 0, -st->scroll);
}

//惯性滑动动画：将 scroll 滑动到 dest
static void func_user_setting_slide(user_setting_t *st, s32 dest)
{
    dest = MAX(0, MIN(st->scroll_max, dest));
    u32 tick = tick_get();
    while (st->scroll != dest) {
        if (!tick_check_expire(tick, SETTING_TICK_MS)) {
            func_process();
            continue;
        }
        tick = tick_get();
        if (st->scroll < dest) {
            st->scroll += SETTING_STEP;
            if (st->scroll > dest) {
                st->scroll = dest;
            }
        } else {
            st->scroll -= SETTING_STEP;
            if (st->scroll < dest) {
                st->scroll = dest;
            }
        }
        func_user_setting_apply(st);
        func_process();
    }
}

//设置页面主流程
void func_user_setting_open(void)
{
    user_setting_t st = {0};
    void (*open_page)(void) = NULL;
    s32 last_scroll = 0;                                        //子页面返回后恢复列表滚动位置

    while (true) {
        compo_form_t *frm = func_user_setting_form_create(&st);
        if (frm == NULL) {
            return;
        }
        st.scroll = last_scroll;
        func_user_setting_apply(&st);
        func_process();

        bool show = true;
        while (show) {
            size_msg_t msg = msg_dequeue();
            switch (msg) {
            case MSG_CTP_SHORT_UP:
            case MSG_CTP_SHORT_DOWN: {
                s32 dx, dy;
                s32 start = st.scroll;
                while (ctp_get_dxy(&dx, &dy)) {
                    st.scroll = start - dy;
                    func_user_setting_apply(&st);
                    func_process();
                }
                //抬手后按甩动速度做惯性滑动
                s32 flick = -ctp_get_last_dxy().y;
                if (flick != 0) {
                    func_user_setting_slide(&st, st.scroll + flick * SETTING_FLICK_GAIN);
                }
                break;
            }

            case MSG_CTP_CLICK: {
                point_t pt = ctp_get_sxy();
                if (pt.x >= SETTING_BACK_ICON_CX - SETTING_BACK_ICON_SIZE / 2 &&
                    pt.x <= SETTING_BACK_ICON_CX + SETTING_BACK_ICON_SIZE / 2 &&
                    pt.y >= SETTING_BACK_ICON_CY - SETTING_BACK_ICON_SIZE / 2 &&
                    pt.y <= SETTING_BACK_ICON_CY + SETTING_BACK_ICON_SIZE / 2) {
                    //点击左上角返回图标退出
                    show = false;
                } else if (pt.x >= SETTING_ROW_LEFT && pt.x <= SETTING_ROW_LEFT + SETTING_ROW_W) {
                    //列表项点击：按滚动偏移换算到列表内容坐标
                    s32 y = pt.y + st.scroll - SETTING_LIST_TOP;
                    if (y >= 0) {
                        int idx = y / SETTING_ROW_STRIDE;
                        if (idx < SETTING_ITEM_CNT && y % SETTING_ROW_STRIDE < SETTING_ROW_H &&
                            tbl_setting_item[idx].open != NULL) {
                            open_page = tbl_setting_item[idx].open;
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

        last_scroll = st.scroll;
        compo_form_destroy(frm);
        func_process();

        if (open_page == NULL) {
            return;
        }
        //打开子页面，返回后重建当前设置页面（form 池仅支持两级共存）
        open_page();
        open_page = NULL;
        func_process();
    }
}
