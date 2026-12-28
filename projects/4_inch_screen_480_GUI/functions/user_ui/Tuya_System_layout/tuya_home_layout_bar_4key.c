#include "include.h"
#include "tuya_layout_manage.h"

//---------------- 主页 BAR 4键布局：2行 x 2列 ----------------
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

//主页 BAR 4键布局(带底部导航栏)
const tuya_layout_t tuya_home_layout_bar_4key = {
    TUYA_LAYOUT_BAR_4KEY, "BAR_4KEY", 4, true, layout_4key_keys, false
};
