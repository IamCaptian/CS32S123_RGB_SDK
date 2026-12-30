#include "include.h"
#include "func.h"
#include "func_user_setting.h"
#include "Common/func_user_keypad.h"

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
#define SETTING_ROW_RIGHT       (GUI_SCREEN_CENTER_X + SETTING_ROW_W / 2)
#define SETTING_ROW_ICON_DX     (SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE / 2)
#define SETTING_ROW_TEXT_LEFT   (SETTING_ROW_ICON_PAD + SETTING_ROW_ICON_SIZE + SETTING_ROW_TEXT_GAP)

//列表项右侧选择框参数
#define SETTING_SELECT_W        88                              //选择框宽度
#define SETTING_SELECT_H        48                              //选择框高度
#define SETTING_SELECT_PAD_R    16                              //选择框距列表项右边缘间距
#define SETTING_SELECT_RADIUS   12                              //选择框圆角
#define SETTING_SELECT_ALPHA    0x40                            //选择框透明度
#define SETTING_SELECT_CX       (SETTING_ROW_RIGHT - SETTING_SELECT_PAD_R - SETTING_SELECT_W / 2)

//选择弹出菜单参数
#define SETTING_MENU_W          96                              //弹出菜单宽度
#define SETTING_MENU_ITEM_H     48                              //菜单项高度
#define SETTING_MENU_GAP        4                               //菜单项间距
#define SETTING_MENU_ITEM_STRIDE (SETTING_MENU_ITEM_H + SETTING_MENU_GAP)
#define SETTING_MENU_DISP_CNT   4                               //弹出菜单最多同时显示的选项数
#define SETTING_MENU_TEXT_CNT   (SETTING_MENU_DISP_CNT + 1)     //菜单内复用的文字控件数(含半露项)
#define SETTING_MENU_MAX_H      (SETTING_MENU_DISP_CNT * SETTING_MENU_ITEM_H + (SETTING_MENU_DISP_CNT - 1) * SETTING_MENU_GAP)
#define SETTING_MENU_RADIUS     12                              //弹出菜单圆角
#define SETTING_MENU_ALPHA      0xE0                            //弹出菜单透明度
#define SETTING_MENU_MARGIN     8                               //弹出菜单距屏幕边缘间距

//滑动动画参数
#define SETTING_TICK_MS         16
#define SETTING_STEP            24
#define SETTING_FLICK_GAIN      2                               //抬手甩动惯性系数(px/采样)

//列表项定义
typedef struct {
    const char *name;                                           //显示文字
    u32 icon;                                                   //图标资源
    u8 option_cnt;                                              //下拉框可选值数量(1 ~ option_cnt)
} setting_item_t;

static const setting_item_t tbl_setting_item[] = {
    {"DALI设置",     UI_BUF_DROPDOWN_ICON_DROP_SET_ICON_BIN,          2},
    {"亮度设置",     UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN,           2},
    {"开启组网",     UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN,             2},
    {"关于本机",     UI_BUF_HOME_ICON_HOME_ICON_READ_BIN,             2},
    {"网络状态",     UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN,            2},
    {"语言设置",     UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN,          2},
    {"时间设置",     UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN,             2},
    {"恢复出厂设置", UI_BUF_DROPDOWN_ICON_DROP_SET_ICON_BIN,          2},
    {"重启设备",     UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN,             20},
};
#define SETTING_ITEM_CNT        ((int)(sizeof(tbl_setting_item) / sizeof(tbl_setting_item[0])))

//列表可见高度与最大可滚动距离
#define SETTING_VIEW_H          (GUI_SCREEN_HEIGHT - SETTING_LIST_TOP - SETTING_LIST_BOTTOM_PAD)
#define SETTING_CONTENT_H       (SETTING_ITEM_CNT * SETTING_ROW_H + (SETTING_ITEM_CNT - 1) * SETTING_ROW_GAP)
#define SETTING_SCROLL_MAX      ((SETTING_CONTENT_H > SETTING_VIEW_H) ? (SETTING_CONTENT_H - SETTING_VIEW_H) : 0)

//各列表项选择值(0表示未设置，按1处理)
static u8 setting_sel[SETTING_ITEM_CNT];

//DALI设置点击后请求打开数字键盘
static bool s_open_keypad = false;

//DALI设置键盘结果回调：仅打印验证，实际项目可写入 sys_cb/全局状态
static void dali_keypad_result(u32 value, bool confirmed)
{
    if (confirmed) {
        printf("DALI keypad ok: %u\n", (unsigned)value);
    } else {
        printf("DALI keypad cancel\n");
    }
}

typedef struct {
    compo_form_t *frm;
    widget_page_t *list_page;
    widget_text_t *sel_txt[SETTING_ITEM_CNT];           //选择框数值文字
    compo_shape_t *menu_bg;                             //弹出菜单背景
    widget_page_t *menu_page;                           //弹出菜单内容页(裁剪可滚动选项)
    widget_text_t *menu_txt[SETTING_MENU_TEXT_CNT];     //菜单内复用的选项文字
    s16 menu_cy;                                        //弹出菜单中心 Y
    s16 menu_h;                                         //弹出菜单当前高度
    s32 menu_scroll;                                    //弹出菜单滚动偏移
    s32 menu_scroll_max;                                //弹出菜单最大滚动偏移
    u8 menu_opt_cnt;                                    //弹出菜单选项总数
    int menu_item;                                      //弹出菜单对应的列表项索引，<0 表示未打开
    s32 scroll;                                         //当前列表滚动偏移
    s32 scroll_max;                                     //列表最大滚动偏移
} user_setting_t;

//获取列表项当前选择值(1 ~ option_cnt)
static u8 setting_sel_get(int idx)
{
    u8 max = tbl_setting_item[idx].option_cnt;
    u8 val = setting_sel[idx];
    if (val < 1 || val > max) {
        val = 1;
    }
    return val;
}

//更新显示的数字(支持1~99)
static void setting_sel_text_set(widget_text_t *txt, u8 val)
{
    char buf[4];
    snprintf(buf, sizeof(buf), "%d", val);
    widget_text_set(txt, buf);
}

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

//创建数字文字控件(选择框数值/菜单选项)
static widget_text_t *setting_text_create_num(widget_page_t *parent, u8 val, s16 x, s16 y)
{
    widget_text_t *txt = widget_text_create(parent, 4);
    widget_text_set_font(txt, UI_BUF_0FONT_FONT_NUM_24_BIN);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    setting_sel_text_set(txt, val);
    widget_set_pos(txt, x, y);
    return txt;
}

//创建单个列表项：圆角背景 + 图标 + 文字 + 右侧选择框
static void setting_row_create(user_setting_t *st, int idx, s16 cy)
{
    const setting_item_t *item = &tbl_setting_item[idx];

    //圆角背景卡片
    compo_shape_t *bg = compo_shape_create_for_page(st->frm, st->list_page, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(bg, COLOR_BLACK);
    compo_shape_set_alpha(bg, SETTING_ROW_ALPHA);
    compo_shape_set_radius(bg, SETTING_ROW_RADIUS);
    compo_shape_set_location(bg, GUI_SCREEN_CENTER_X, cy, SETTING_ROW_W, SETTING_ROW_H);

    //左侧图标
    widget_icon_t *icon = widget_icon_create(st->list_page, item->icon);
    widget_set_pos(icon, SETTING_ROW_LEFT + SETTING_ROW_ICON_DX, cy);

    //标题文字
    setting_text_create_left(st->list_page, item->name, SETTING_ROW_LEFT + SETTING_ROW_TEXT_LEFT, cy);

    //右侧选择框背景
    compo_shape_t *sel_bg = compo_shape_create_for_page(st->frm, st->list_page, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(sel_bg, COLOR_WHITE);
    compo_shape_set_alpha(sel_bg, SETTING_SELECT_ALPHA);
    compo_shape_set_radius(sel_bg, SETTING_SELECT_RADIUS);
    compo_shape_set_location(sel_bg, SETTING_SELECT_CX, cy, SETTING_SELECT_W, SETTING_SELECT_H);

    //选择框当前数值
    st->sel_txt[idx] = setting_text_create_num(st->list_page, setting_sel_get(idx), SETTING_SELECT_CX, cy);
}

//按菜单滚动偏移刷新当前可见的选项文字
static void setting_menu_refresh(user_setting_t *st)
{
    st->menu_scroll = MAX(0, MIN(st->menu_scroll_max, st->menu_scroll));
    widget_page_set_client(st->menu_page, 0, -st->menu_scroll);

    int base = st->menu_scroll / SETTING_MENU_ITEM_STRIDE;
    for (u8 k = 0; k < SETTING_MENU_TEXT_CNT; k++) {
        int idx = base + k;
        widget_text_t *txt = st->menu_txt[k];
        if (idx >= st->menu_opt_cnt) {
            widget_set_visible(txt, false);
            continue;
        }
        setting_sel_text_set(txt, (u8)(idx + 1));
        widget_set_pos(txt, SETTING_MENU_W / 2,
                       SETTING_MENU_ITEM_H / 2 + idx * SETTING_MENU_ITEM_STRIDE - st->menu_scroll);
        widget_set_visible(txt, true);
    }
}

//隐藏选择值弹出菜单
static void setting_menu_hide(user_setting_t *st)
{
    if (st->menu_bg) {
        compo_shape_set_visible(st->menu_bg, false);
    }
    if (st->menu_page) {
        widget_set_visible(st->menu_page, false);
    }
    st->menu_item = -1;
}

//判断坐标是否落在弹出菜单区域内
static bool setting_menu_contains(user_setting_t *st, point_t pt)
{
    if (st->menu_item < 0) {
        return false;
    }
    return (pt.x >= SETTING_SELECT_CX - SETTING_MENU_W / 2 &&
            pt.x <= SETTING_SELECT_CX + SETTING_MENU_W / 2 &&
            pt.y >= st->menu_cy - st->menu_h / 2 &&
            pt.y <= st->menu_cy + st->menu_h / 2);
}

//在选中列表项的右侧选择框下方/上方弹出选项菜单
static void setting_menu_show(user_setting_t *st, int item, s16 sel_cy)
{
    u8 opt_cnt = tbl_setting_item[item].option_cnt;
    u8 disp_cnt = MIN(opt_cnt, SETTING_MENU_DISP_CNT);
    s16 menu_h = disp_cnt * SETTING_MENU_ITEM_H + (disp_cnt - 1) * SETTING_MENU_GAP;

    //优先显示在选择框下方，超出屏幕底部则翻到上方
    s16 cy = sel_cy + SETTING_SELECT_H / 2 + 4 + menu_h / 2;
    if (cy + menu_h / 2 > GUI_SCREEN_HEIGHT - SETTING_MENU_MARGIN) {
        cy = sel_cy - SETTING_SELECT_H / 2 - 4 - menu_h / 2;
    }
    cy = MAX(SETTING_MENU_MARGIN + menu_h / 2,
             MIN(GUI_SCREEN_HEIGHT - SETTING_MENU_MARGIN - menu_h / 2, cy));

    st->menu_opt_cnt = opt_cnt;
    st->menu_h = menu_h;
    st->menu_cy = cy;
    st->menu_scroll_max = (opt_cnt > disp_cnt) ? ((opt_cnt - disp_cnt) * SETTING_MENU_ITEM_STRIDE) : 0;
    //打开时让当前选中项尽量居中显示
    st->menu_scroll = (setting_sel_get(item) - 1) * SETTING_MENU_ITEM_STRIDE
                      - ((disp_cnt - 1) * SETTING_MENU_ITEM_STRIDE) / 2;
    if (st->menu_scroll < 0) {
        st->menu_scroll = 0;
    }
    if (st->menu_scroll > st->menu_scroll_max) {
        st->menu_scroll = st->menu_scroll_max;
    }
    st->menu_item = item;

    compo_shape_set_size(st->menu_bg, SETTING_MENU_W, menu_h);
    compo_shape_set_pos(st->menu_bg, SETTING_SELECT_CX, cy);
    compo_shape_set_visible(st->menu_bg, true);

    widget_set_location(st->menu_page, SETTING_SELECT_CX, cy, SETTING_MENU_W, menu_h);
    widget_set_visible(st->menu_page, true);
    setting_menu_refresh(st);
}

//弹出菜单拖动结束后对齐到整行
static void setting_menu_snap(user_setting_t *st)
{
    if (st->menu_scroll_max <= 0) {
        return;
    }
    s32 half = SETTING_MENU_ITEM_STRIDE / 2;
    s32 snapped = (st->menu_scroll + half) / SETTING_MENU_ITEM_STRIDE * SETTING_MENU_ITEM_STRIDE;
    if (snapped > st->menu_scroll_max) {
        snapped = st->menu_scroll_max;
    }
    if (snapped != st->menu_scroll) {
        st->menu_scroll = snapped;
        setting_menu_refresh(st);
    }
}

//设置页面点击处理：选择框弹出菜单、菜单选项选择
static void func_user_setting_click(user_setting_t *st, point_t pt)
{
    //弹出菜单已打开：点击菜单内选项生效，点击菜单外关闭
    if (st->menu_item >= 0) {
        if (setting_menu_contains(st, pt)) {
            s16 rel_y = pt.y - (st->menu_cy - st->menu_h / 2) + st->menu_scroll;
            if (rel_y >= 0) {
                int idx = rel_y / SETTING_MENU_ITEM_STRIDE;
                s16 offset = rel_y % SETTING_MENU_ITEM_STRIDE;
                if (idx < st->menu_opt_cnt && offset <= SETTING_MENU_ITEM_H) {
                    int item = st->menu_item;
                    setting_sel[item] = (u8)(idx + 1);
                    setting_sel_text_set(st->sel_txt[item], (u8)(idx + 1));
                    setting_menu_hide(st);
                    return;
                }
            }
            return;
        }
        setting_menu_hide(st);
        return;
    }

    //列表可见区域外不响应
    if (pt.y < SETTING_LIST_TOP || pt.y > GUI_SCREEN_HEIGHT - SETTING_LIST_BOTTOM_PAD) {
        return;
    }

    //按当前滚动偏移找到命中的列表项
    for (int i = 0; i < SETTING_ITEM_CNT; i++) {
        s16 cy = SETTING_LIST_TOP + SETTING_ROW_H / 2 + i * SETTING_ROW_STRIDE - st->scroll;
        if (pt.y >= cy - SETTING_ROW_H / 2 && pt.y <= cy + SETTING_ROW_H / 2) {
            //DALI设置：点击整行触发数字键盘输入
            if (i == 0) {
                s_open_keypad = true;
                return;
            }
            //其他项：仅响应右侧选择框区域弹出菜单
            if (pt.x >= SETTING_SELECT_CX - SETTING_SELECT_W / 2 &&
                pt.x <= SETTING_SELECT_CX + SETTING_SELECT_W / 2) {
                setting_menu_show(st, i, cy);
            }
            return;
        }
    }
}

//创建设置页面窗体：顶部标题栏 + 可滚动列表 + 选择弹出菜单
static compo_form_t *func_user_setting_form_create(user_setting_t *st)
{
    compo_form_t *frm = compo_form_create(true);
    if (frm == NULL) {
        return NULL;
    }
    st->frm = frm;
    st->menu_item = -1;
    compo_form_set_bg(frm, UI_BUF_WALLPAPER_HOME_BG_IMG_BIN);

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
    compo_shape_set_alpha(header, SETTING_HEADER_ALPHA);
    compo_shape_set_location(header, GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2, GUI_SCREEN_WIDTH, SETTING_HEADER_H);

    //标题文字
    setting_text_create_center(frm->page_body, "设置", GUI_SCREEN_CENTER_X, SETTING_HEADER_H / 2);

    //选择值弹出菜单（置顶，默认隐藏）
    compo_shape_t *menu_bg = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(menu_bg, COLOR_BLACK);
    compo_shape_set_alpha(menu_bg, SETTING_MENU_ALPHA);
    compo_shape_set_radius(menu_bg, SETTING_MENU_RADIUS);
    compo_shape_set_location(menu_bg, SETTING_SELECT_CX, 0, SETTING_MENU_W, SETTING_MENU_MAX_H);
    st->menu_bg = menu_bg;

    //菜单内容页：限制可见高度，内部选项通过 page client 偏移滚动
    widget_page_t *menu_page = widget_page_create(frm->page_body);
    widget_set_location(menu_page, SETTING_SELECT_CX, 0, SETTING_MENU_W, SETTING_MENU_MAX_H);
    st->menu_page = menu_page;
    for (u8 i = 0; i < SETTING_MENU_TEXT_CNT; i++) {
        st->menu_txt[i] = setting_text_create_num(menu_page, i + 1, SETTING_MENU_W / 2, SETTING_MENU_ITEM_H / 2);
    }
    setting_menu_hide(st);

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
            s32 dx, dy;
            //弹出菜单打开且手指在菜单内：滚动菜单选项
            if (st.menu_item >= 0 && st.menu_scroll_max > 0 && setting_menu_contains(&st, ctp_get_sxy())) {
                s32 start = st.menu_scroll;
                while (ctp_get_dxy(&dx, &dy)) {
                    st.menu_scroll = start - dy;
                    setting_menu_refresh(&st);
                    func_process();
                }
                setting_menu_snap(&st);
                break;
            }

            //其他位置：收起选择值弹出菜单，滚动列表
            setting_menu_hide(&st);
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

        case MSG_CTP_CLICK:
            func_user_setting_click(&st, ctp_get_sxy());
            break;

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

        //DALI设置请求打开键盘：退出设置弹窗
        if (s_open_keypad) {
            show = false;
        }
    }

    compo_form_destroy(frm);
    func_process();

    //弹窗销毁后再跳转键盘，避免与主页窗体叠加成第三个窗体
    if (s_open_keypad) {
        s_open_keypad = false;
        keypad_param_t param = {
            .title = "DALI设置",
            .max_len = 3,
            .min_val = 0,
            .max_val = 254,
            .init_val = 0,
        };
        func_user_keypad_open(&param, dali_keypad_result);
    }
}
