#include "include.h"
#include "func.h"
#include "func_user_dropdown.h"

//下拉页面布局参数
#define DROPDOWN_PANEL_H        (GUI_SCREEN_HEIGHT * 3 / 4)     //面板高度
#define DROPDOWN_PANEL_ALPHA    0xb0                            //面板透明度
#define DROPDOWN_MASK_ALPHA     140                             //遮罩透明度
#define DROPDOWN_PANEL_RADIUS   24                              //面板圆角
#define DROPDOWN_ICON_DX        125
#define DROPDOWN_ICON_Y_TOP     105
#define DROPDOWN_ICON_Y_BOT     255

//滑动动画参数
#define DROPDOWN_TICK_MS        18
#define DROPDOWN_STEP           (GUI_SCREEN_HEIGHT / 12)

//拖动判定参数
#define DROPDOWN_DRAG_SWITCH    (DROPDOWN_PANEL_H / 3)          //拖动距离阈值
#define DROPDOWN_DRAG_FLICK     20                              //抬手甩动阈值(px/采样)

//下拉页面占位图标
static const u32 dropdown_icon[4] = {
    UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN,
    UI_BUF_HOME_ICON_HOME_ICON_READ_BIN,
};

typedef struct {
    compo_form_t *frm;
    widget_page_t *panel;
    compo_shape_t *mask;
} user_dropdown_t;

//按展开偏移刷新面板位置与遮罩透明度
static void func_user_dropdown_apply(user_dropdown_t *dd, s32 offset)
{
    offset = MAX(0, MIN(DROPDOWN_PANEL_H, offset));
    //offset: 0 收起(面板在屏幕上方)  DROPDOWN_PANEL_H 完全展开
    widget_page_set_client(dd->panel, 0, offset - DROPDOWN_PANEL_H);
    compo_shape_set_alpha(dd->mask, (u8)(DROPDOWN_MASK_ALPHA * offset / DROPDOWN_PANEL_H));
}

//创建下拉页面窗体：半透明遮罩 + 顶部面板
static compo_form_t *func_user_dropdown_form_create(user_dropdown_t *dd)
{
    compo_form_t *frm = compo_form_create(true);

    //遮罩层
    compo_shape_t *mask = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(mask, COLOR_BLACK);
    compo_shape_set_alpha(mask, 0);
    compo_shape_set_location(mask, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);

    //面板页：整体上下平移实现展开/收起
    widget_page_t *panel = widget_page_create(frm->page_body);
    widget_set_location(panel, GUI_SCREEN_CENTER_X, GUI_SCREEN_CENTER_Y, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT);

    //面板背景
    compo_shape_t *bg = compo_shape_create_for_page(frm, panel, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(bg, COLOR_BLACK);
    compo_shape_set_alpha(bg, DROPDOWN_PANEL_ALPHA);
    compo_shape_set_radius(bg, DROPDOWN_PANEL_RADIUS);
    compo_shape_set_location(bg, GUI_SCREEN_CENTER_X, DROPDOWN_PANEL_H / 2, GUI_SCREEN_WIDTH, DROPDOWN_PANEL_H);

    //占位内容：2x2 图标
    for (u8 i = 0; i < 4; i++) {
        s16 x = GUI_SCREEN_CENTER_X + ((i & 1) ? DROPDOWN_ICON_DX : -DROPDOWN_ICON_DX);
        s16 y = (i < 2) ? DROPDOWN_ICON_Y_TOP : DROPDOWN_ICON_Y_BOT;

        widget_icon_t *icon_bg = widget_icon_create(panel, UI_BUF_HOME_ICON_HOME_BTN_BG_TYPE1_RELEASE_BIN);
        widget_set_pos(icon_bg, x, y);
        widget_set_alpha(icon_bg, 0xC0);

        widget_icon_t *icon = widget_icon_create(panel, dropdown_icon[i]);
        widget_set_pos(icon, x, y);
    }

    dd->frm = frm;
    dd->panel = panel;
    dd->mask = mask;
    return frm;
}

//剩余位移动画：将 offset 滑动到 dest
static void func_user_dropdown_slide(user_dropdown_t *dd, s32 *offset, s32 dest)
{
    u32 tick = tick_get();
    while (*offset != dest) {
        if (!tick_check_expire(tick, DROPDOWN_TICK_MS)) {
            func_process();
            continue;
        }
        tick = tick_get();
        if (*offset < dest) {
            *offset += DROPDOWN_STEP;
            if (*offset > dest) {
                *offset = dest;
            }
        } else {
            *offset -= DROPDOWN_STEP;
            if (*offset < dest) {
                *offset = dest;
            }
        }
        func_user_dropdown_apply(dd, *offset);
        func_process();
    }
}

//下拉页面主流程
void func_user_dropdown_open(void)
{
    user_dropdown_t dd = {0};
    compo_form_t *frm = func_user_dropdown_form_create(&dd);
    if (frm == NULL) {
        return;
    }

    s32 offset = 0;
    s32 dx, dy;
    func_user_dropdown_apply(&dd, offset);
    func_process();

    //下滑跟手阶段
    while (ctp_get_dxy(&dx, &dy)) {
        offset = MIN(DROPDOWN_PANEL_H, MAX(0, dy));
        func_user_dropdown_apply(&dd, offset);
        func_process();
    }

    //抬手：下拉距离足够或向下甩动足够则展开，否则回弹收起
    point_t last_dxy = ctp_get_last_dxy();
    bool to_open = (offset >= DROPDOWN_DRAG_SWITCH) || (last_dxy.y >= DROPDOWN_DRAG_FLICK);
    func_user_dropdown_slide(&dd, &offset, to_open ? DROPDOWN_PANEL_H : 0);

    if (!to_open) {
        compo_form_destroy(frm);
        func_process();
        return;
    }

    //展开后消息循环
    bool show = true;
    while (show) {
        size_msg_t msg = msg_dequeue();
        switch (msg) {
        case MSG_CTP_SHORT_UP: {
            //上滑跟手收回
            offset = DROPDOWN_PANEL_H;
            while (ctp_get_dxy(&dx, &dy)) {
                offset = MAX(0, MIN(DROPDOWN_PANEL_H, DROPDOWN_PANEL_H + dy));
                func_user_dropdown_apply(&dd, offset);
                func_process();
            }
            last_dxy = ctp_get_last_dxy();
            bool to_close = (offset <= DROPDOWN_PANEL_H - DROPDOWN_DRAG_SWITCH) || (last_dxy.y <= -DROPDOWN_DRAG_FLICK);
            func_user_dropdown_slide(&dd, &offset, to_close ? 0 : DROPDOWN_PANEL_H);
            show = !to_close;
            break;
        }

        case MSG_CTP_CLICK: {
            //点击面板外遮罩区域收起
            point_t pt = ctp_get_sxy();
            if (pt.y >= DROPDOWN_PANEL_H) {
                show = false;
            }
            break;
        }

        case KU_BACK:
            show = false;
            break;

        //展开状态下忽略页面切换手势
        case MSG_CTP_SHORT_LEFT:
        case MSG_CTP_SHORT_RIGHT:
        case MSG_CTP_SHORT_DOWN:
        case MSG_QDEC_FORWARD:
        case MSG_QDEC_BACKWARD:
            break;

        default:
            func_message(msg);
            break;
        }
        func_process();
    }

    //收起动画
    if (offset > 0) {
        func_user_dropdown_slide(&dd, &offset, 0);
    }
    compo_form_destroy(frm);
    func_process();
}
