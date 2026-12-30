#include "include.h"
#include "func.h"
#include "func_user_setting_language.h"

//语言页面布局参数
#define LANGUAGE_HEADER_H       84                              //顶部标题栏高度
#define LANGUAGE_TITLE_CY       (LANGUAGE_HEADER_H / 2)         //标题文字中心 Y
#define LANGUAGE_CARD_TOP       96                              //选项卡片上边距
#define LANGUAGE_CARD_W         432                             //选项卡片宽度
#define LANGUAGE_CARD_H         144                             //选项卡片高度(两个选项竖向排列)
#define LANGUAGE_CARD_RADIUS    12                              //选项卡片圆角
#define LANGUAGE_CARD_ALPHA     0x20                            //选项卡片透明度
#define LANGUAGE_CARD_LEFT      (GUI_SCREEN_CENTER_X - LANGUAGE_CARD_W / 2)
#define LANGUAGE_CARD_CY        (LANGUAGE_CARD_TOP + LANGUAGE_CARD_H / 2)
#define LANGUAGE_OPT_CN_CY      (LANGUAGE_CARD_TOP + LANGUAGE_CARD_H / 4)          //上半区中心
#define LANGUAGE_OPT_EN_CY      (LANGUAGE_CARD_TOP + LANGUAGE_CARD_H * 3 / 4)      //下半区中心
#define LANGUAGE_LINE_W         (LANGUAGE_CARD_W - 48)          //分隔线宽度
#define LANGUAGE_LINE_H         2                               //分隔线高度
#define LANGUAGE_LINE_ALPHA     0x60                            //分隔线透明度
#define LANGUAGE_TEXT_PAD       24                              //文字距卡片左边缘间距
#define LANGUAGE_CHECK_ICON_SIZE 32                             //右侧选中图标尺寸
#define LANGUAGE_CHECK_ICON_CX  (LANGUAGE_CARD_LEFT + LANGUAGE_CARD_W - LANGUAGE_TEXT_PAD - LANGUAGE_CHECK_ICON_SIZE / 2)
#define LANGUAGE_BACK_ICON_SIZE 48                              //左上角返回图标尺寸
#define LANGUAGE_BACK_ICON_MARGIN 16                            //返回图标距上/左边缘间距
#define LANGUAGE_BACK_ICON_CX   (LANGUAGE_BACK_ICON_MARGIN + LANGUAGE_BACK_ICON_SIZE / 2)
#define LANGUAGE_BACK_ICON_CY   (LANGUAGE_BACK_ICON_MARGIN + LANGUAGE_BACK_ICON_SIZE / 2)

#define LANGUAGE_OPT_CNT        2                               //选项数量

enum {
    LANGUAGE_OPT_CN = 0,                                        //中文
    LANGUAGE_OPT_EN,                                            //英文
};

static const char *tbl_language_name[LANGUAGE_OPT_CNT] = {
    "中文",
    "英文",
};

typedef struct {
    compo_form_t *frm;
    widget_text_t *text[LANGUAGE_OPT_CNT];
    widget_icon_t *check[LANGUAGE_OPT_CNT];
    int selected;                                               //当前选中项索引
} user_setting_language_t;

//创建左对齐文字控件：left 为文字左边缘，cy 为文字中心 Y
static widget_text_t *language_text_create_left(widget_page_t *parent, const char *text, s16 left, s16 cy)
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

//创建居中文字控件
static widget_text_t *language_text_create_center(widget_page_t *parent, const char *text, s16 x, s16 cy)
{
    widget_text_t *txt = widget_text_create(parent, 16);
    widget_text_set_font(txt, UI_BUF_0FONT_FONT_CH_18_BIN);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set(txt, text);
    widget_set_pos(txt, x, cy);
    return txt;
}

//创建右侧选中图标控件
static widget_icon_t *language_check_create(widget_page_t *parent, s16 cy)
{
    widget_icon_t *icon = widget_icon_create(parent, UI_BUF_SETTING_ICON_SET_CHECK_MARK_ICON_BIN);
    widget_set_size(icon, LANGUAGE_CHECK_ICON_SIZE, LANGUAGE_CHECK_ICON_SIZE);
    widget_set_pos(icon, LANGUAGE_CHECK_ICON_CX, cy);
    return icon;
}

//按选中项刷新文字颜色与右侧选中图标：选中项显示对勾图标
static void language_refresh(user_setting_language_t *pg)
{
    for (int i = 0; i < LANGUAGE_OPT_CNT; i++) {
        bool sel = (i == pg->selected);
        widget_text_set_color(pg->text[i], sel ? COLOR_WHITE : COLOR_GRAY);
        widget_set_visible(pg->check[i], sel);
    }
}

//创建语言页面窗体：纯黑背景 + 代码绘制的选项卡片(中文/英文竖向排列) + 左上角返回图标
static compo_form_t *func_user_setting_language_form_create(user_setting_language_t *pg)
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

    //选项卡片背景：圆角半透明矩形
    compo_shape_t *card = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(card, COLOR_WHITE);
    compo_shape_set_alpha(card, LANGUAGE_CARD_ALPHA);
    compo_shape_set_radius(card, LANGUAGE_CARD_RADIUS);
    compo_shape_set_location(card, GUI_SCREEN_CENTER_X, LANGUAGE_CARD_CY, LANGUAGE_CARD_W, LANGUAGE_CARD_H);

    //中英文之间的分隔线：代码绘制的细矩形
    compo_shape_t *line = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(line, COLOR_WHITE);
    compo_shape_set_alpha(line, LANGUAGE_LINE_ALPHA);
    compo_shape_set_location(line, GUI_SCREEN_CENTER_X, LANGUAGE_CARD_CY, LANGUAGE_LINE_W, LANGUAGE_LINE_H);

    //中文、英文选项(竖向排列，文字左对齐，右侧显示选中图标)
    pg->text[LANGUAGE_OPT_CN] = language_text_create_left(frm->page_body, tbl_language_name[LANGUAGE_OPT_CN], LANGUAGE_CARD_LEFT + LANGUAGE_TEXT_PAD, LANGUAGE_OPT_CN_CY);
    pg->text[LANGUAGE_OPT_EN] = language_text_create_left(frm->page_body, tbl_language_name[LANGUAGE_OPT_EN], LANGUAGE_CARD_LEFT + LANGUAGE_TEXT_PAD, LANGUAGE_OPT_EN_CY);
    pg->check[LANGUAGE_OPT_CN] = language_check_create(frm->page_body, LANGUAGE_OPT_CN_CY);
    pg->check[LANGUAGE_OPT_EN] = language_check_create(frm->page_body, LANGUAGE_OPT_EN_CY);

    //默认选中中文
    pg->selected = LANGUAGE_OPT_CN;
    language_refresh(pg);

    //顶部标题
    language_text_create_center(frm->page_body, "时间", GUI_SCREEN_CENTER_X, LANGUAGE_TITLE_CY);

    //左上角返回图标
    widget_icon_t *back_icon = widget_icon_create(frm->page_body, UI_BUF_SETTING_ICON_SET_BACK_ICON_BIN);
    widget_set_pos(back_icon, LANGUAGE_BACK_ICON_CX, LANGUAGE_BACK_ICON_CY);

    return frm;
}

//语言页面主流程
void func_user_setting_language_open(void)
{
    user_setting_language_t pg = {0};
    compo_form_t *frm = func_user_setting_language_form_create(&pg);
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
            if (pt.x >= LANGUAGE_BACK_ICON_CX - LANGUAGE_BACK_ICON_SIZE / 2 &&
                pt.x <= LANGUAGE_BACK_ICON_CX + LANGUAGE_BACK_ICON_SIZE / 2 &&
                pt.y >= LANGUAGE_BACK_ICON_CY - LANGUAGE_BACK_ICON_SIZE / 2 &&
                pt.y <= LANGUAGE_BACK_ICON_CY + LANGUAGE_BACK_ICON_SIZE / 2) {
                //点击左上角返回图标退出
                show = false;
            } else if (pt.x >= LANGUAGE_CARD_LEFT && pt.x <= LANGUAGE_CARD_LEFT + LANGUAGE_CARD_W &&
                       pt.y >= LANGUAGE_CARD_TOP && pt.y <= LANGUAGE_CARD_TOP + LANGUAGE_CARD_H) {
                //点击选项卡片：按上下半区选择中文/英文
                pg.selected = (pt.y < LANGUAGE_CARD_CY) ? LANGUAGE_OPT_CN : LANGUAGE_OPT_EN;
                language_refresh(&pg);
            }
            break;
        }

        case MSG_CTP_SHORT_RIGHT:
        case KU_BACK:
            show = false;
            break;

        //页面内忽略其他切页手势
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
