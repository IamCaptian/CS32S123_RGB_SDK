#include "include.h"
#include "func.h"
#include "func_user_setting_bluetooth.h"

//蓝牙页面布局参数
#define BT_LIST_TOP             96                              //列表首行上边距
#define BT_ROW_W                432                             //列表项宽度(与背景图等宽)
#define BT_ROW_H                72                              //列表项高度(与背景图等高)
#define BT_ROW_LEFT             (GUI_SCREEN_CENTER_X - BT_ROW_W / 2)
#define BT_ROW_TEXT_PAD         24                              //文字距列表项左边缘间距
#define BT_SWITCH_W             51                              //开关图标宽度
#define BT_SWITCH_H             31                              //开关图标高度
#define BT_SWITCH_RIGHT_PAD     20                              //开关距列表项右边缘间距
#define BT_SWITCH_CX            (BT_ROW_LEFT + BT_ROW_W - BT_SWITCH_RIGHT_PAD - BT_SWITCH_W / 2)
#define BT_BACK_ICON_SIZE       48                              //左上角返回图标尺寸
#define BT_BACK_ICON_MARGIN     16                              //返回图标距上/左边缘间距
#define BT_BACK_ICON_CX         (BT_BACK_ICON_MARGIN + BT_BACK_ICON_SIZE / 2)
#define BT_BACK_ICON_CY         (BT_BACK_ICON_MARGIN + BT_BACK_ICON_SIZE / 2)

typedef struct {
    compo_form_t *frm;
    widget_icon_t *switch_icon;                                 //蓝牙开关图标
    bool bt_on;                                                 //蓝牙开关状态
} user_setting_bluetooth_t;

//创建左对齐文字控件：left 为文字左边缘，cy 为文字中心 Y
static widget_text_t *bluetooth_text_create_left(widget_page_t *parent, const char *text, s16 left, s16 cy)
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

//按开关状态刷新图标
static void bluetooth_switch_refresh(user_setting_bluetooth_t *pg)
{
    widget_icon_set(pg->switch_icon, pg->bt_on ? UI_BUF_SETTING_ICON_SET_SWITCH_ON_ICON_BIN
                                                : UI_BUF_SETTING_ICON_SET_SWITCH_OFF_ICON_BIN);
}

//创建蓝牙页面窗体：纯黑背景 + 单个选项栏(文字 + 开关) + 左上角返回图标
static compo_form_t *func_user_setting_bluetooth_form_create(user_setting_bluetooth_t *pg)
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

    //选项栏：背景图 + 文字 + 右侧开关
    s16 cy = BT_LIST_TOP + BT_ROW_H / 2;
    widget_image_t *row_bg = widget_image_create(frm->page_body, UI_BUF_SETTING_ICON_SET_LIST_BG_IMG_BIN);
    widget_set_pos(row_bg, GUI_SCREEN_CENTER_X, cy);

    //测试文本
    bluetooth_text_create_left(frm->page_body, "蓝牙", BT_ROW_LEFT + BT_ROW_TEXT_PAD, cy);

    //右侧开关
    pg->bt_on = false;
    pg->switch_icon = widget_icon_create(frm->page_body, 0);
    widget_set_pos(pg->switch_icon, BT_SWITCH_CX, cy);
    bluetooth_switch_refresh(pg);

    //左上角返回图标
    widget_icon_t *back_icon = widget_icon_create(frm->page_body, UI_BUF_SETTING_ICON_SET_BACK_ICON_BIN);
    widget_set_pos(back_icon, BT_BACK_ICON_CX, BT_BACK_ICON_CY);

    return frm;
}

//蓝牙页面主流程
void func_user_setting_bluetooth_open(void)
{
    user_setting_bluetooth_t pg = {0};
    compo_form_t *frm = func_user_setting_bluetooth_form_create(&pg);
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
            if (pt.x >= BT_BACK_ICON_CX - BT_BACK_ICON_SIZE / 2 &&
                pt.x <= BT_BACK_ICON_CX + BT_BACK_ICON_SIZE / 2 &&
                pt.y >= BT_BACK_ICON_CY - BT_BACK_ICON_SIZE / 2 &&
                pt.y <= BT_BACK_ICON_CY + BT_BACK_ICON_SIZE / 2) {
                //点击左上角返回图标退出
                show = false;
            } else if (pt.x >= BT_ROW_LEFT && pt.x <= BT_ROW_LEFT + BT_ROW_W &&
                       pt.y >= BT_LIST_TOP && pt.y <= BT_LIST_TOP + BT_ROW_H) {
                //点击选项栏切换开关状态(测试)
                pg.bt_on = !pg.bt_on;
                bluetooth_switch_refresh(&pg);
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
