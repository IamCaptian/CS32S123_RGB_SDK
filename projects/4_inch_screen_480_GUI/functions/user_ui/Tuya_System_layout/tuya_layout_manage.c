#include "include.h"
#include "tuya_layout_manage.h"

#if TRACE_EN
#define TUYA_LAYOUT_TRACE(...)          printf(__VA_ARGS__)
#else
#define TUYA_LAYOUT_TRACE(...)
#endif

//---------------- 涂鸦 480x480 键位几何参数 ----------------
//所有键底图宽 210，2 列排布：左列中心 135，右列中心 345
#define TUYA_KEY_W                      210
#define TUYA_KEY_COL_LEFT               135
#define TUYA_KEY_COL_RIGHT              345

//2键/4键底图高度 166，6键 107，8键 77（与 TUYA_BAR_*_BTN_BG_* 资源尺寸一致）
#define TUYA_KEY_H_4ROW                 166
#define TUYA_KEY_H_6KEY                 107
#define TUYA_KEY_H_8KEY                 77

//---------------- 2键布局：1行 x 2列 ----------------
//2键专用列中心：左右两列各向外微移 TUYA_KEY2_X_GAP/2，使两列间留出间隙
#define TUYA_KEY2_X_GAP                 10
#define TUYA_KEY2_COL_LEFT              (TUYA_KEY_COL_LEFT - TUYA_KEY2_X_GAP / 2)
#define TUYA_KEY2_COL_RIGHT             (TUYA_KEY_COL_RIGHT + TUYA_KEY2_X_GAP / 2)

//2键整体上下偏移微调：正值下移，负值上移
#define TUYA_KEY2_Y_OFFSET              0
#define TUYA_KEY2_ROW_Y                 (329 + TUYA_KEY2_Y_OFFSET)

static const tuya_key_slot_t layout_2key_keys[] = {
    { TUYA_KEY2_COL_LEFT,  TUYA_KEY2_ROW_Y, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY2_COL_RIGHT, TUYA_KEY2_ROW_Y, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//---------------- 4键布局：2行 x 2列 ----------------
//4键专用列中心：左右两列各向外微移 TUYA_KEY4_X_GAP/2，使两列间留出间隙
#define TUYA_KEY4_X_GAP                 10
#define TUYA_KEY4_COL_LEFT              (TUYA_KEY_COL_LEFT - TUYA_KEY4_X_GAP / 2)
#define TUYA_KEY4_COL_RIGHT             (TUYA_KEY_COL_RIGHT + TUYA_KEY4_X_GAP / 2)

//4键专用行中心：上下两行各向外微移 TUYA_KEY4_Y_GAP/2，使两行间留出间隙
#define TUYA_KEY4_Y_GAP                 10
//4键整体上下偏移微调：正值下移，负值上移
#define TUYA_KEY4_Y_OFFSET              -10
#define TUYA_KEY4_ROW_TOP               (163 - TUYA_KEY4_Y_GAP / 2 + TUYA_KEY4_Y_OFFSET)
#define TUYA_KEY4_ROW_BOT               (329 + TUYA_KEY4_Y_GAP / 2 + TUYA_KEY4_Y_OFFSET)
static const tuya_key_slot_t layout_4key_keys[] = {
    { TUYA_KEY4_COL_LEFT,  TUYA_KEY4_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY4_COL_RIGHT, TUYA_KEY4_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY4_COL_LEFT,  TUYA_KEY4_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY4_COL_RIGHT, TUYA_KEY4_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_4ROW,
      { UI_BUF_TUYA_BAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//---------------- 6键布局：3行 x 2列 ----------------
//6键专用列中心：左右两列各向外微移 TUYA_KEY6_X_GAP/2，使两列间留出间隙
#define TUYA_KEY6_X_GAP                 10
#define TUYA_KEY6_COL_LEFT              (TUYA_KEY_COL_LEFT - TUYA_KEY6_X_GAP / 2)
#define TUYA_KEY6_COL_RIGHT             (TUYA_KEY_COL_RIGHT + TUYA_KEY6_X_GAP / 2)

//6键专用行中心：上下两行各向外微移 TUYA_KEY6_Y_GAP/2，使行间留出间隙
#define TUYA_KEY6_Y_GAP                 10
//6键整体上下偏移微调：正值下移，负值上移
#define TUYA_KEY6_Y_OFFSET              -30
#define TUYA_KEY6_ROW_TOP               (144 - TUYA_KEY6_Y_GAP / 2 + TUYA_KEY6_Y_OFFSET)
#define TUYA_KEY6_ROW_MID               (251 + TUYA_KEY6_Y_OFFSET)
#define TUYA_KEY6_ROW_BOT               (358 + TUYA_KEY6_Y_GAP / 2 + TUYA_KEY6_Y_OFFSET)

static const tuya_key_slot_t layout_6key_keys[] = {
    { TUYA_KEY6_COL_LEFT,  TUYA_KEY6_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY6_COL_RIGHT, TUYA_KEY6_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY6_COL_LEFT,  TUYA_KEY6_ROW_MID, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY6_COL_RIGHT, TUYA_KEY6_ROW_MID, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY6_COL_LEFT,  TUYA_KEY6_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY6_COL_RIGHT, TUYA_KEY6_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_6KEY,
      { UI_BUF_TUYA_BAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
};

//---------------- 8键布局：4行 x 2列 ----------------
static const tuya_key_slot_t layout_8key_keys[] = {
    { TUYA_KEY_COL_LEFT,  142, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 142, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  219, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 219, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  296, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 296, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  373, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 373, TUYA_KEY_W, TUYA_KEY_H_8KEY,
      { UI_BUF_TUYA_BAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_BAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
};

//---------------- NOBAR 版(无底部导航栏)：键区占满全屏，顶部小时间保留 ----------------
//NOBAR 4/6键底图 210x127，8键 210x92（与 TUYA_NOBAR_*_BTN_BG_* 资源尺寸一致）
//NOBAR 2键与4键共用 NOBAR/FOUR 底图
#define TUYA_KEY_H_NOBAR_4_6KEY         127
#define TUYA_KEY_H_NOBAR_8KEY           92

//NOBAR 2键：1行 x 2列
static const tuya_key_slot_t layout_nobar_2key_keys[] = {
    { TUYA_KEY_COL_LEFT,  330, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 330, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//NOBAR 4键：2行 x 2列
static const tuya_key_slot_t layout_nobar_4key_keys[] = {
    { TUYA_KEY_COL_LEFT,  170, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 170, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  309, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 309, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//NOBAR 6键：3行 x 2列
static const tuya_key_slot_t layout_nobar_6key_keys[] = {
    { TUYA_KEY_COL_LEFT,  111, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 111, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  248, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 248, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  385, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 385, TUYA_KEY_W, TUYA_KEY_H_NOBAR_4_6KEY,
      { UI_BUF_TUYA_NOBAR_SIX_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_SIX_BTN_BG_PRESS_BIN }, 0xFF },
};

//NOBAR 8键：4行 x 2列
static const tuya_key_slot_t layout_nobar_8key_keys[] = {
    { TUYA_KEY_COL_LEFT,  90,  TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 90,  TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  190, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 190, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  290, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 290, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_LEFT,  390, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_KEY_COL_RIGHT, 390, TUYA_KEY_W, TUYA_KEY_H_NOBAR_8KEY,
      { UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_EIGHT_BTN_BG_PRESS_BIN }, 0xFF },
};

//布局清单：所有档位的唯一入口
static const tuya_layout_t layout_tbl[TUYA_LAYOUT_CNT] = {
    { TUYA_LAYOUT_BAR_2KEY,   "BAR_2KEY",   2, true,  layout_2key_keys,       false },
    { TUYA_LAYOUT_BAR_4KEY,   "BAR_4KEY",   4, true,  layout_4key_keys,       false },
    { TUYA_LAYOUT_BAR_6KEY,   "BAR_6KEY",   6, true,  layout_6key_keys,       true  },
    { TUYA_LAYOUT_BAR_8KEY,   "BAR_8KEY",   8, true,  layout_8key_keys,       false },
    { TUYA_LAYOUT_NOBAR_2KEY, "NOBAR_2KEY", 2, false, layout_nobar_2key_keys, false },
    { TUYA_LAYOUT_NOBAR_4KEY, "NOBAR_4KEY", 4, false, layout_nobar_4key_keys, false },
    { TUYA_LAYOUT_NOBAR_6KEY, "NOBAR_6KEY", 6, false, layout_nobar_6key_keys, true  },
    { TUYA_LAYOUT_NOBAR_8KEY, "NOBAR_8KEY", 8, false, layout_nobar_8key_keys, false },
};

//键控件句柄池(创建一次，热切换只刷新不重建)
typedef struct {
    widget_icon_t *bg;
    widget_icon_t *icon;
    widget_text_t *label;               //图标下方汉字
    widget_text_t *status;              //最下方状态指示文本
} tuya_key_widget_t;

//按键图标与文字布局参数
#define TUYA_KEY_DEFAULT_TEXT           "开关"
#define TUYA_KEY_DEFAULT_STATUS         "场景"
//图标下方汉字字体(可随意更换，改字体后按实际字高同步调整 TUYA_KEY_LABEL_H)
#define TUYA_KEY_TEXT_FONT              UI_BUF_0FONT_FONT_CH_18_BIN
//状态指示文本字体(可随意更换，改字体后按实际字高同步调整 TUYA_KEY_STATUS_H)
#define TUYA_KEY_STATUS_FONT            UI_BUF_0FONT_FONT_CH_15_BIN
//图标下方汉字颜色
#define TUYA_KEY_TEXT_COLOR             COLOR_WHITE
//状态指示文本颜色(可改 COLOR_WHITE / COLOR_GREEN / COLOR_GRAY / COLOR_RED 等)
#define TUYA_KEY_STATUS_COLOR           COLOR_GRAY
#define TUYA_KEY_LABEL_H                22      //图标下方汉字字体高度
#define TUYA_KEY_STATUS_H               17      //状态指示文本字体高度
#define TUYA_KEY_TEXT_GAP               2       //图标与图标下方汉字的间距
#define TUYA_KEY_TEXT_LINE_GAP          5       //"图标下方汉字"与"状态指示文本"两行之间的间距
#define TUYA_KEY_GROUP_MARGIN           4       //图标/文字组与键上下边缘预留
#define TUYA_KEY_ICON_LIFT              ((TUYA_KEY_TEXT_GAP + TUYA_KEY_LABEL_H + TUYA_KEY_TEXT_LINE_GAP + TUYA_KEY_STATUS_H) / 2)   //图标中心相对键中心上移量
#define TUYA_KEY_HORIZ_MARGIN           16      //横向排版(图标居左)按键底图左右内边距
#define TUYA_KEY_HORIZ_GAP              8       //横向排版图标与右侧文字间距

static tuya_key_widget_t s_key_widgets[TUYA_LAYOUT_KEY_MAX];
static tuya_layout_id_e s_layout_id = TUYA_LAYOUT_BAR_4KEY;
static bool s_inited = false;
static s16 s_pressed_key = -1;

void tuya_layout_init(void)
{
    if (s_inited) {
        return;
    }
    s_inited = true;
    s_layout_id = TUYA_LAYOUT_NOBAR_2KEY;     //TODO: 后续改为从 NVS 读取上次保存的布局档位
    TUYA_LAYOUT_TRACE("tuya layout init: %s\n", layout_tbl[s_layout_id].name);
}

const tuya_layout_t *tuya_layout_get_active(void)
{
    return &layout_tbl[s_layout_id];
}

const tuya_layout_t *tuya_layout_get(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return NULL;
    }
    return &layout_tbl[id];
}

bool tuya_layout_switch(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return false;
    }
    s_layout_id = id;
    s_pressed_key = -1;
    //TODO: 布局档位持久化到 NVS
    TUYA_LAYOUT_TRACE("tuya layout switch: %s\n", layout_tbl[s_layout_id].name);
    return true;
}

//创建汉字文本控件(图标下方两行文字共用，字体/颜色由调用方传入)
static widget_text_t *tuya_key_text_create(widget_page_t *parent, u32 font_res, u16 color, const char *text)
{
    widget_text_t *txt = widget_text_create(parent, 8);
    widget_text_set_font(txt, font_res);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set_color(txt, color);
    widget_text_set(txt, text);
    widget_set_visible(txt, false);
    return txt;
}

void tuya_layout_view_create(widget_page_t *parent)
{
    s_inited = true;
    s_pressed_key = -1;
    for (u8 i = 0; i < TUYA_LAYOUT_KEY_MAX; i++) {
        //底图、图标先以空资源创建，实际资源由 refresh 按档位加载
        s_key_widgets[i].bg = widget_icon_create(parent, 0);
        s_key_widgets[i].icon = widget_icon_create(parent, 0);
        s_key_widgets[i].label = tuya_key_text_create(parent, TUYA_KEY_TEXT_FONT, TUYA_KEY_TEXT_COLOR, TUYA_KEY_DEFAULT_TEXT);
        s_key_widgets[i].status = tuya_key_text_create(parent, TUYA_KEY_STATUS_FONT, TUYA_KEY_STATUS_COLOR, TUYA_KEY_DEFAULT_STATUS);

        widget_set_visible(s_key_widgets[i].bg, false);
        widget_set_visible(s_key_widgets[i].icon, false);
    }
}

void tuya_layout_view_destroy(void)
{
    memset(s_key_widgets, 0, sizeof(s_key_widgets));
    s_pressed_key = -1;
}

//按键图标显示尺寸：按底图高度预留图标下方两行文字空间，最大 64
static s16 tuya_key_icon_size(const tuya_key_slot_t *slot)
{
    s16 text_h = TUYA_KEY_LABEL_H + TUYA_KEY_STATUS_H + TUYA_KEY_TEXT_GAP + TUYA_KEY_TEXT_LINE_GAP + TUYA_KEY_GROUP_MARGIN;
    s16 size = slot->h - text_h;

    if (size > 64) {
        size = 64;
    }
    if (size < 32) {
        size = 32;
    }
    return (s16)(size & ~1);            //缩放尺寸取偶数
}

//按键两行文字的中心 Y：line=0 为图标下方汉字，line=1 为最下方状态指示文本
static s16 tuya_key_text_y(const tuya_key_slot_t *slot, s16 icon_size, u8 line)
{
    s16 y = slot->y - TUYA_KEY_ICON_LIFT + icon_size / 2 + TUYA_KEY_TEXT_GAP + TUYA_KEY_LABEL_H / 2;
    if (line == 1) {
        y += TUYA_KEY_LABEL_H / 2 + TUYA_KEY_TEXT_LINE_GAP + TUYA_KEY_STATUS_H / 2;
    }
    return y;
}

//横向排版时两行文字的中心 Y：整组在按键内垂直居中
static s16 tuya_key_text_y_horiz(const tuya_key_slot_t *slot, u8 line)
{
    s16 total_h = TUYA_KEY_LABEL_H + TUYA_KEY_TEXT_LINE_GAP + TUYA_KEY_STATUS_H;
    s16 y = slot->y - total_h / 2 + TUYA_KEY_LABEL_H / 2;
    if (line == 1) {
        y += TUYA_KEY_LABEL_H / 2 + TUYA_KEY_TEXT_LINE_GAP + TUYA_KEY_STATUS_H / 2;
    }
    return y;
}

//横向排版时两行文字的中心 X：放在图标右侧剩余区域中心
static s16 tuya_key_text_x_horiz(const tuya_key_slot_t *slot, s16 icon_size)
{
    s16 left = slot->x - slot->w / 2 + TUYA_KEY_HORIZ_MARGIN + icon_size + TUYA_KEY_HORIZ_GAP;
    s16 right = slot->x + slot->w / 2 - TUYA_KEY_HORIZ_MARGIN;
    return (s16)((left + right) / 2);
}

//应用单个按键图标资源与位置(内部使用)
static void tuya_key_apply_icon(u8 key_idx, u32 icon_res)
{
    tuya_key_widget_t *w = &s_key_widgets[key_idx];
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (w->icon == NULL || key_idx >= L->key_cnt) {
        return;
    }
    const tuya_key_slot_t *slot = &L->keys[key_idx];
    s16 icon_size = tuya_key_icon_size(slot);
    s16 icon_x = slot->x;
    s16 icon_y = slot->y - TUYA_KEY_ICON_LIFT;

    if (L->key_horizontal) {
        icon_x = (s16)(slot->x - slot->w / 2 + TUYA_KEY_HORIZ_MARGIN + icon_size / 2);
        icon_y = slot->y;
    }

    if (icon_res != 0) {
        //先换图再缩放，避免切换资源后尺寸恢复成原图尺寸
        widget_icon_set(w->icon, icon_res);
        widget_set_size(w->icon, icon_size, icon_size);
        widget_set_pos(w->icon, icon_x, icon_y);
        widget_set_visible(w->icon, true);
    } else {
        widget_set_visible(w->icon, false);
    }
}

//应用单个按键的两行文字(内部使用)
static void tuya_key_apply_textwidget(u8 key_idx, widget_text_t *txt, u8 line, const char *text)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (txt == NULL || key_idx >= L->key_cnt) {
        return;
    }
    const tuya_key_slot_t *slot = &L->keys[key_idx];
    s16 icon_size = tuya_key_icon_size(slot);
    s16 text_x = slot->x;
    s16 text_y = tuya_key_text_y(slot, icon_size, line);

    if (L->key_horizontal) {
        text_x = tuya_key_text_x_horiz(slot, icon_size);
        text_y = tuya_key_text_y_horiz(slot, line);
    }

    widget_set_pos(txt, text_x, text_y);
    if (text != NULL && text[0] != '\0') {
        widget_text_set(txt, text);
        widget_set_visible(txt, true);
    } else {
        widget_set_visible(txt, false);
    }
}

void tuya_layout_view_refresh(const tuya_key_content_t *content, u8 content_cnt)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    for (u8 i = 0; i < TUYA_LAYOUT_KEY_MAX; i++) {
        tuya_key_widget_t *w = &s_key_widgets[i];
        if (w->bg == NULL || w->icon == NULL) {
            continue;
        }

        if (i >= L->key_cnt) {
            widget_set_visible(w->bg, false);
            widget_set_visible(w->icon, false);
            widget_set_visible(w->label, false);
            widget_set_visible(w->status, false);
            continue;
        }

        const tuya_key_slot_t *slot = &L->keys[i];
        widget_icon_set(w->bg, slot->bg[TUYA_KEY_STATE_RELEASE]);
        widget_set_alpha(w->bg, slot->alpha);
        widget_set_pos(w->bg, slot->x, slot->y);
        widget_set_visible(w->bg, true);

        u32 icon_res = (content != NULL && i < content_cnt) ? content[i].icon_res : 0;
        tuya_key_apply_icon(i, icon_res);

        const char *text = (content != NULL && i < content_cnt) ? content[i].text : NULL;
        tuya_key_apply_textwidget(i, w->label, 0, (text != NULL) ? text : TUYA_KEY_DEFAULT_TEXT);

        const char *status = (content != NULL && i < content_cnt) ? content[i].status : NULL;
        tuya_key_apply_textwidget(i, w->status, 1, (status != NULL) ? status : TUYA_KEY_DEFAULT_STATUS);
    }
}

void tuya_layout_key_set_icon(u8 key_idx, u32 icon_res)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (key_idx >= L->key_cnt) {
        return;
    }
    tuya_key_apply_icon(key_idx, icon_res);
}

void tuya_layout_key_set_text(u8 key_idx, const char *text)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (key_idx >= L->key_cnt) {
        return;
    }
    tuya_key_apply_textwidget(key_idx, s_key_widgets[key_idx].label, 0, text);
}

void tuya_layout_key_set_status(u8 key_idx, const char *text)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (key_idx >= L->key_cnt) {
        return;
    }
    tuya_key_apply_textwidget(key_idx, s_key_widgets[key_idx].status, 1, text);
}

void tuya_layout_key_set_status_color(u8 key_idx, u16 color)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (key_idx >= L->key_cnt || s_key_widgets[key_idx].status == NULL) {
        return;
    }
    widget_text_set_color(s_key_widgets[key_idx].status, color);
}

void tuya_layout_key_set_state(u8 key_idx, tuya_key_state_e state)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    if (key_idx >= L->key_cnt || state >= TUYA_KEY_STATE_CNT || s_key_widgets[key_idx].bg == NULL) {
        return;
    }
    u32 res = L->keys[key_idx].bg[state];
    if (res != 0) {
        widget_icon_set(s_key_widgets[key_idx].bg, res);
    }
}

s16 tuya_layout_hit_key(s16 x, s16 y)
{
    const tuya_layout_t *L = &layout_tbl[s_layout_id];

    for (u8 i = 0; i < L->key_cnt; i++) {
        const tuya_key_slot_t *k = &L->keys[i];
        s16 x0 = k->x - k->w / 2;
        s16 y0 = k->y - k->h / 2;
        if (x >= x0 && x < x0 + k->w && y >= y0 && y < y0 + k->h) {
            return (s16)i;
        }
    }
    return -1;
}

s16 tuya_layout_message(size_msg_t msg)
{
    switch (msg) {
    case MSG_CTP_TOUCH: {
        point_t pt = ctp_get_sxy();
        s16 idx = tuya_layout_hit_key(pt.x, pt.y);
        if (s_pressed_key >= 0 && s_pressed_key != idx) {
            tuya_layout_key_set_state((u8)s_pressed_key, TUYA_KEY_STATE_RELEASE);
        }
        s_pressed_key = idx;
        if (idx >= 0) {
            tuya_layout_key_set_state((u8)idx, TUYA_KEY_STATE_PRESS);
        }
        return -1;
    }

    case MSG_CTP_CLICK: {
        point_t pt = ctp_get_sxy();
        s16 idx = tuya_layout_hit_key(pt.x, pt.y);
        if (s_pressed_key >= 0) {
            tuya_layout_key_set_state((u8)s_pressed_key, TUYA_KEY_STATE_RELEASE);
        }
        s_pressed_key = -1;
        return idx;
    }

    case MSG_CTP_LONG_LIFT:
    case MSG_CTP_COVER:
        if (s_pressed_key >= 0) {
            tuya_layout_key_set_state((u8)s_pressed_key, TUYA_KEY_STATE_RELEASE);
        }
        s_pressed_key = -1;
        return -1;

    default:
        return -1;
    }
}
