#include "include.h"
#include "tuya_layout_manage.h"

//---------------- 主页 BAR 6键布局：3行 x 2列 ----------------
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

//主页 BAR 6键布局(带底部导航栏，图标/文字横向排版)
const tuya_layout_t tuya_home_layout_bar_6key = {
    TUYA_LAYOUT_BAR_6KEY, "BAR_6KEY", 6, true, layout_6key_keys, true
};
