#include "include.h"
#include "func.h"
#include "func_user_setting.h"

//---------------- 设置页面布局参数 ----------------
#define SETTING_HEADER_H        84                              //顶部标题栏高度
#define SETTING_HEADER_ALPHA    0xE0                            //标题栏透明度
#define SETTING_LIST_TOP        (SETTING_HEADER_H + 12)         //列表首行上边距
#define SETTING_LIST_BOTTOM_PAD 12                              //列表底部留白
#define SETTING_ROW_W           432                             //列表项宽度
#define SETTING_ROW_H           84                              //列表项高度
#define SETTING_ROW_GAP         12                              //列表项间距
#define SETTING_ROW_STRIDE      (SETTING_ROW_H + SETTING_ROW_GAP)
#define SETTING_ROW_RADIUS      16                              //列表项圆角
#define SETTING_ROW_ALPHA       0x80                            //列表项透明度
#define SETTING_ROW_ICON_SIZE   64                              //列表项图标尺寸(64x64)
#define SETTING_ROW_ICON_PAD    16                              //图标距列表项左边缘间距
#define SETTING_ROW_TEXT_GAP    12                              //文字与图标间距
#define SETTING_ROW_LEFT        (GUI_SCREEN_CENTER_X - SETTING_ROW_W / 2)
#define SETTING_ROW_ICON_DX     (SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE / 2)
#define SETTING_ROW_TEXT_LEFT   (SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE + SETTING_ROW_TEXT_GAP)

//滑动动画参数
#define SETTING_TICK_MS         16
#define SETTING_STEP            24
#define SETTING_FLICK_GAIN      2                               //抬手甩动惯性系数(px/采样)

//列表项定义
typedef struct {
    const char *name;                                           //显示文字
    u32 icon;                                                   //图标资源
} setting_item_t;

static const setting_item_t tbl_setting_item[] = {
    {"DALI设置",     UI_BUF_DROPDOWN_ICON_DROP_SET_ICON_BIN},
    {"亮度设置",     UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN},
    {"开启组网",     UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN},
    {"关于本机",     UI_BUF_HOME_ICON_HOME_ICON_READ_BIN},
    {"网络状态",     UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN},
    {"语言设置",     UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN},
    {"时间设置",     UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN},
    {"恢复出厂设置", UI_BUF_DROPDOWN_ICON_DROP_SET_ICON_BIN},
    {"重启设备",     UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN},
};
#define SETTING_ITEM_CNT        ((int)(sizeof(tbl_setting_item) / sizeof(tbl_setting_item[0])))

//列表可见高度与最大可滚动距离
#define SETTING_VIEW_H          (GUI_SCREEN_HEIGHT - SETTING_LIST_TOP - SETTING_LIST_BOTTOM_PAD)
#define SETTING_CONTENT_H       (SETTING_ITEM_CNT * SETTING_ROW_H + (SETTING_ITEM_CNT - 1) * SETTING_ROW_GAP)
#define SETTING_SCROLL_MAX      ((SETTING_CONTENT_H > SETTING_VIEW_H) ? (SETTING_CONTENT_H - SETTING_VIEW_H) : 0)

typedef struct {
    compo_form_t *frm;
    widget_page_t *list_page;
    s32 scroll;                     //当前滚动偏移
    s32 scroll_max;                 //最大滚动偏移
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

//创建单个列表项：圆角背景 + 图标 + 文字
static void setting_row_create(compo_form_t *frm, widget_page_t *list_page, const setting_item_t *item, s16 cy)
{
    //圆角背景卡片
    compo_shape_t *bg = compo_shape_create_for_page(frm, list_page, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(bg, COLOR_BLACK);
    compo_shape_set_alpha(bg, SETTING_ROW_ALPHA);
    compo_shape_set_radius(bg, SETTING_ROW_RADIUS);
    compo_shape_set_location(bg, GUI_SCREEN_CENTER_X, cy, SETTING_ROW_W, SETTING_ROW_H);

    //左侧图标
    widget_icon_t *icon = widget_icon_create(list_page, item->icon);
    widget_set_pos(icon, SETTING_ROW_LEFT + SETTING_ROW_ICON_DX, cy);

    //标题文字
    setting_text_create_left(list_page, item->name, SETTING_ROW_LEFT + SETTING_ROW_TEXT_LEFT, cy);
}

//创建设置页面窗体：顶部标题栏 + 可滚动列表
static compo_form_t *func_user_setting_form_create(user_setting_t *st)
{
    compo_form_t *frm = compo_form_create(true);
    if (frm == NULL) {
        return NULL;
    }
    compo_form_set_bg(frm, UI_BUF_WALLPAPER_HOME_BG_IMG_BIN);

    //列表页：整体上下平移实现滚动
    widget_page_t *list_page = widget_page_create(frm->page_body);
    widget_set_location(list_page, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);

    //列表项
    for (int i = 0; i < SETTING_ITEM_CNT; i++) {
        s16 cy = SETTING_LIST_TOP + SETTING_ROW_H / 2 + i * SETTING_ROW_STRIDE;
        setting_row_create(frm, list_page, &tbl_setting_item[i], cy);
    }

    //顶部标题栏背景（后创建，覆盖滚动到标题区域的列表项）
    compo_shape_t *header = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(header, COLOR_BLACK);
    compo_shape_set_alpha(header, SETTING_HEADER_ALPHA);
    compo_shape_set_location(header, GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2, GUI_SCREEN_WIDTH, SETTING_HEADER_H);

    //标题文字
    setting_text_create_center(frm->page_body, "设置", GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2);

    st->frm = frm;
    st->list_page = list_page;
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
    compo_form_t *frm = func_user_setting_form_create(&st);
    if (frm == NULL) {
        return;
    }
    func_user_setting_apply(&st);
    func_process();

    bool show = true;
    while (show) {
        size_msg_t msg = msg_dequeue();
        switch (msg) {
        case MSG_CTP_SHORT_UP:
        case MSG_CTP_SHORT_DOWN: {
            //上下滑动跟手滚动
            s32 start = st.scroll;
            s32 dx, dy;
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

        case MSG_CTP_SHORT_RIGHT:
        case KU_BACK:
            show = false;
            break;

        //列表页内忽略其他切页手势与点击（点击项后续再绑定具体功能）
        case MSG_CTP_CLICK:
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
}
