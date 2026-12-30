#include "include.h"
#include "func.h"
#include "func_user_setting_layout_nobar.h"
#include "Tuya_System_layout/tuya_home_layout.h"

//布局预览页面布局参数
#define LAYOUT_PREVIEW_ICON_SIZE 180                            //预览图显示尺寸
#define LAYOUT_PREVIEW_COLS      2                              //每行预览图数量
#define LAYOUT_PREVIEW_GAP_X     24                             //预览图横向间距
#define LAYOUT_PREVIEW_GAP_Y     16                             //预览图纵向间距
#define LAYOUT_PREVIEW_TOP       92                             //预览图首行上边距
#define LAYOUT_PREVIEW_LEFT      ((GUI_SCREEN_WIDTH - (LAYOUT_PREVIEW_COLS * LAYOUT_PREVIEW_ICON_SIZE + (LAYOUT_PREVIEW_COLS - 1) * LAYOUT_PREVIEW_GAP_X)) / 2)
#define LAYOUT_PREVIEW_CX(i)     (LAYOUT_PREVIEW_LEFT + LAYOUT_PREVIEW_ICON_SIZE / 2 + ((i) % LAYOUT_PREVIEW_COLS) * (LAYOUT_PREVIEW_ICON_SIZE + LAYOUT_PREVIEW_GAP_X))
#define LAYOUT_PREVIEW_CY(i)     (LAYOUT_PREVIEW_TOP + LAYOUT_PREVIEW_ICON_SIZE / 2 + ((i) / LAYOUT_PREVIEW_COLS) * (LAYOUT_PREVIEW_ICON_SIZE + LAYOUT_PREVIEW_GAP_Y))
#define LAYOUT_BACK_ICON_SIZE    48                             //左上角返回图标尺寸
#define LAYOUT_BACK_ICON_MARGIN  16                             //返回图标距上/左边缘距离
#define LAYOUT_BACK_ICON_CX      (LAYOUT_BACK_ICON_MARGIN + LAYOUT_BACK_ICON_SIZE / 2)
#define LAYOUT_BACK_ICON_CY      (LAYOUT_BACK_ICON_MARGIN + LAYOUT_BACK_ICON_SIZE / 2)

//预览图项定义
typedef struct {
    tuya_layout_id_e id;                                        //对应主页布局档位
    u32 res_cel;                                                //选中效果图
    u32 res_unsel;                                              //未选中效果图
} layout_preview_item_t;

static const layout_preview_item_t tbl_preview_item[] = {
    {TUYA_LAYOUT_NOBAR_2KEY, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_TWO_CEL_BIN, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_TWO_UNCEL_BIN},
    {TUYA_LAYOUT_NOBAR_4KEY, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_FOUR_CEL_BIN, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_FOUR_UNCEL_BIN},
    {TUYA_LAYOUT_NOBAR_6KEY, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_SIX_CEL_BIN, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_SIX_UNCEL_BIN},
    {TUYA_LAYOUT_NOBAR_8KEY, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_EIGHT_CEL_BIN, UI_BUF_LAYOUT_NOBAR_ICON_LAYOUT_EIGHT_UNCEL_BIN},
};
#define LAYOUT_PREVIEW_CNT        ((int)(sizeof(tbl_preview_item) / sizeof(tbl_preview_item[0])))

typedef struct {
    compo_form_t *frm;
    widget_icon_t *icon[LAYOUT_PREVIEW_CNT];
    int selected;                                               //当前选中项索引，-1 表示无选中
} user_setting_layout_preview_t;

//按选中项刷新各预览图资源（先换图再缩放，避免切换资源后尺寸恢复原图尺寸）
static void layout_preview_refresh(user_setting_layout_preview_t *pg)
{
    for (int i = 0; i < LAYOUT_PREVIEW_CNT; i++) {
        widget_icon_set(pg->icon[i], (i == pg->selected) ? tbl_preview_item[i].res_cel : tbl_preview_item[i].res_unsel);
        widget_set_size(pg->icon[i], LAYOUT_PREVIEW_ICON_SIZE, LAYOUT_PREVIEW_ICON_SIZE);
    }
}

//创建布局预览页面窗体：纯黑背景 + 2x2 预览图 + 左上角返回图标
static compo_form_t *func_user_setting_layout_form_create(user_setting_layout_preview_t *pg)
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

    //当前主页布局对应本页的选中项
    pg->selected = -1;
    tuya_layout_id_e cur = tuya_home_layout_current()->id;
    for (int i = 0; i < LAYOUT_PREVIEW_CNT; i++) {
        if (tbl_preview_item[i].id == cur) {
            pg->selected = i;
        }
    }

    //预览图
    for (int i = 0; i < LAYOUT_PREVIEW_CNT; i++) {
        pg->icon[i] = widget_icon_create(frm->page_body, 0);
        widget_set_pos(pg->icon[i], LAYOUT_PREVIEW_CX(i), LAYOUT_PREVIEW_CY(i));
    }
    layout_preview_refresh(pg);

    //左上角返回图标
    widget_icon_t *back_icon = widget_icon_create(frm->page_body, UI_BUF_SETTING_ICON_SET_BACK_ICON_BIN);
    widget_set_pos(back_icon, LAYOUT_BACK_ICON_CX, LAYOUT_BACK_ICON_CY);

    return frm;
}

//不带导航栏布局预览页面主流程
void func_user_setting_layout_nobar_open(void)
{
    user_setting_layout_preview_t pg = {0};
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
                break;
            }

            //点击预览图：选中并应用到主页布局
            for (int i = 0; i < LAYOUT_PREVIEW_CNT; i++) {
                if (pt.x >= LAYOUT_PREVIEW_CX(i) - LAYOUT_PREVIEW_ICON_SIZE / 2 &&
                    pt.x <= LAYOUT_PREVIEW_CX(i) + LAYOUT_PREVIEW_ICON_SIZE / 2 &&
                    pt.y >= LAYOUT_PREVIEW_CY(i) - LAYOUT_PREVIEW_ICON_SIZE / 2 &&
                    pt.y <= LAYOUT_PREVIEW_CY(i) + LAYOUT_PREVIEW_ICON_SIZE / 2) {
                    pg.selected = i;
                    layout_preview_refresh(&pg);
                    tuya_home_layout_set(tbl_preview_item[i].id);
                    break;
                }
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
