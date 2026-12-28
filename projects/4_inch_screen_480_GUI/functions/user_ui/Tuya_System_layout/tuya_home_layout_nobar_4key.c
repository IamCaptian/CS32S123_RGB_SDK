#include "include.h"
#include "tuya_layout_manage.h"

//---------------- 主页 NOBAR 4键布局(无底部导航栏)：2行 x 2列 ----------------
//4键专用列中心：左右两列各向外微移 TUYA_NOBAR4_X_GAP/2，额外拉开两列间距
#define TUYA_NOBAR4_X_GAP               10
#define TUYA_NOBAR4_COL_LEFT            (TUYA_KEY_COL_LEFT - TUYA_NOBAR4_X_GAP / 2)
#define TUYA_NOBAR4_COL_RIGHT           (TUYA_KEY_COL_RIGHT + TUYA_NOBAR4_X_GAP / 2)

//4键专用行中心：上下两行各向外微移 TUYA_NOBAR4_Y_GAP/2，额外拉开两行间距
//底图 NOBAR/FOUR 尺寸 210x196，基准行中心 156/364 使两行默认保留 12 像素间隙并整体居中
#define TUYA_NOBAR4_Y_GAP               10
//4键整体上下偏移微调：正值下移，负值上移
#define TUYA_NOBAR4_Y_OFFSET            0
#define TUYA_NOBAR4_ROW_TOP             (156 - TUYA_NOBAR4_Y_GAP / 2 + TUYA_NOBAR4_Y_OFFSET)
#define TUYA_NOBAR4_ROW_BOT             (364 + TUYA_NOBAR4_Y_GAP / 2 + TUYA_NOBAR4_Y_OFFSET)

static const tuya_key_slot_t layout_nobar_4key_keys[] = {
    { TUYA_NOBAR4_COL_LEFT,  TUYA_NOBAR4_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_NOBAR4_COL_RIGHT, TUYA_NOBAR4_ROW_TOP, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_NOBAR4_COL_LEFT,  TUYA_NOBAR4_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_NOBAR4_COL_RIGHT, TUYA_NOBAR4_ROW_BOT, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//主页 NOBAR 4键布局(无底部导航栏)
const tuya_layout_t tuya_home_layout_nobar_4key = {
    TUYA_LAYOUT_NOBAR_4KEY, "NOBAR_4KEY", 4, false, layout_nobar_4key_keys, false
};
