#include "include.h"
#include "tuya_layout_manage.h"

//---------------- 主页 BAR 2键布局：1行 x 2列 ----------------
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

//主页 BAR 2键布局(带底部导航栏)
const tuya_layout_t tuya_home_layout_bar_2key = {
    TUYA_LAYOUT_BAR_2KEY, "BAR_2KEY", 2, true, layout_2key_keys, false
};
