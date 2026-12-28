#include "include.h"
#include "tuya_layout_manage.h"

//---------------- 主页 NOBAR 2键布局(无底部导航栏)：1行 x 2列 ----------------
//NOBAR 2键与4键共用 NOBAR/FOUR 底图
//2键专用列中心：左右两列各向外微移 TUYA_NOBAR2_X_GAP/2，额外拉开两列间距
#define TUYA_NOBAR2_X_GAP               10
#define TUYA_NOBAR2_COL_LEFT            (TUYA_KEY_COL_LEFT - TUYA_NOBAR2_X_GAP / 2)
#define TUYA_NOBAR2_COL_RIGHT           (TUYA_KEY_COL_RIGHT + TUYA_NOBAR2_X_GAP / 2)

//2键整体上下偏移微调：正值下移，负值上移
#define TUYA_NOBAR2_Y_OFFSET            10
#define TUYA_NOBAR2_ROW_Y               (330 + TUYA_NOBAR2_Y_OFFSET)

static const tuya_key_slot_t layout_nobar_2key_keys[] = {
    { TUYA_NOBAR2_COL_LEFT,  TUYA_NOBAR2_ROW_Y, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
    { TUYA_NOBAR2_COL_RIGHT, TUYA_NOBAR2_ROW_Y, TUYA_KEY_W, TUYA_KEY_H_NOBAR_FOUR,
      { UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_RELEASE_BIN, UI_BUF_TUYA_NOBAR_FOUR_BTN_BG_PRESS_BIN }, 0xFF },
};

//主页 NOBAR 2键布局(无底部导航栏)
const tuya_layout_t tuya_home_layout_nobar_2key = {
    TUYA_LAYOUT_NOBAR_2KEY, "NOBAR_2KEY", 2, false, layout_nobar_2key_keys, false
};
