#include "include.h"
#include "func.h"
#include "func_user_keypad.h"

#if TRACE_EN
#define TRACE(...)              printf(__VA_ARGS__)
#else
#define TRACE(...)
#endif

//组件ID
enum {
    COMPO_ID_TXT_DISP = 1,
};

#define KEYPAD_MAX_LEN          9                               //u32 最多支持 9 位

//页面布局(480x480)
#define KEYPAD_TITLE_Y          36                              //标题中心 Y
#define KEYPAD_DISP_Y           100                             //输入显示框中心 Y
#define KEYPAD_DISP_W           432                             //输入显示框宽度
#define KEYPAD_DISP_H           56                              //输入显示框高度
#define KEYPAD_DISP_RADIUS      12                              //输入显示框圆角
#define KEYPAD_DISP_ALPHA       0x40                            //输入显示框透明度

#define KEYPAD_COLS             3
#define KEYPAD_ROWS             4
#define KEYPAD_KEY_W            136                             //按键宽度
#define KEYPAD_KEY_H            64                              //按键高度
#define KEYPAD_KEY_GAP_X        12                              //按键水平间距
#define KEYPAD_KEY_GAP_Y        12                              //按键垂直间距
#define KEYPAD_KEY_RADIUS       12                              //按键圆角
#define KEYPAD_KEY_ALPHA        0x80                            //按键透明度

#define KEYPAD_GRID_TOP         150                             //按键区顶部 Y
#define KEYPAD_GRID_W           (KEYPAD_COLS * KEYPAD_KEY_W + (KEYPAD_COLS - 1) * KEYPAD_KEY_GAP_X)
#define KEYPAD_GRID_LEFT        (GUI_SCREEN_CENTER_X - KEYPAD_GRID_W / 2)
#define KEYPAD_GRID_STRIDE_X    (KEYPAD_KEY_W + KEYPAD_KEY_GAP_X)
#define KEYPAD_GRID_STRIDE_Y    (KEYPAD_KEY_H + KEYPAD_KEY_GAP_Y)

#define KEYPAD_KEY_CNT          (KEYPAD_COLS * KEYPAD_ROWS)

typedef struct f_user_keypad_t_ {
    u32 value;                                                  //当前输入值
    u8 len;                                                     //当前输入位数，0 表示空
} f_user_keypad_t;

//按键类型
typedef enum {
    KEYPAD_KEY_DIGIT,                                           //数字键
    KEYPAD_KEY_DEL,                                             //删除键
    KEYPAD_KEY_OK,                                              //确定键
} keypad_key_kind_t;

typedef struct {
    u8 kind;
    u8 digit;                                                   //数字键的数值
} keypad_key_t;

//按键表：3列x4行，行优先
// 1 2 3
// 4 5 6
// 7 8 9
// 删除 0 确定
static const keypad_key_t tbl_keypad_key[KEYPAD_KEY_CNT] = {
    {KEYPAD_KEY_DIGIT, 1}, {KEYPAD_KEY_DIGIT, 2}, {KEYPAD_KEY_DIGIT, 3},
    {KEYPAD_KEY_DIGIT, 4}, {KEYPAD_KEY_DIGIT, 5}, {KEYPAD_KEY_DIGIT, 6},
    {KEYPAD_KEY_DIGIT, 7}, {KEYPAD_KEY_DIGIT, 8}, {KEYPAD_KEY_DIGIT, 9},
    {KEYPAD_KEY_DEL,    0},
    {KEYPAD_KEY_DIGIT, 0},
    {KEYPAD_KEY_OK,     0},
};

//键盘打开参数与结果回调：独立页面跨页保存
static keypad_param_t s_keypad_param;
static keypad_result_cb_t s_keypad_cb;

//获取有效最大输入位数
static u8 keypad_max_len(void)
{
    u8 max_len = s_keypad_param.max_len;
    if (max_len < 1) {
        max_len = 1;
    } else if (max_len > KEYPAD_MAX_LEN) {
        max_len = KEYPAD_MAX_LEN;
    }
    return max_len;
}

//初始化输入值
static void keypad_init(f_user_keypad_t *kp)
{
    u32 pow10 = 1;
    u8 max_len = keypad_max_len();
    for (u8 i = 0; i < max_len; i++) {
        pow10 *= 10;
    }
    u32 value = s_keypad_param.init_val;
    if (value >= pow10) {
        value %= pow10;                                         //超出位数截断高位
    }
    kp->value = value;
    kp->len = 0;
    while (value > 0) {
        kp->len++;
        value /= 10;
    }
}

//刷新输入显示
static void keypad_display_refresh(f_user_keypad_t *kp)
{
    compo_textbox_t *txt = compo_getobj_byid(COMPO_ID_TXT_DISP);
    if (txt == NULL) {
        return;
    }
    char buf[12];
    snprintf(buf, sizeof(buf), "%u", (unsigned)kp->value);
    compo_textbox_set(txt, buf);
}

//输入数字
static void keypad_input_digit(f_user_keypad_t *kp, u8 digit)
{
    u8 max_len = keypad_max_len();

    if (kp->len == 0) {
        kp->value = digit;
        kp->len = 1;
        return;
    }
    //首位为 0 时直接替换，避免出现前导 0
    if (kp->len == 1 && kp->value == 0) {
        kp->value = digit;
        return;
    }
    if (kp->len >= max_len) {
        return;
    }
    u32 new_val = kp->value * 10 + digit;
    if (new_val > s_keypad_param.max_val) {
        return;
    }
    kp->value = new_val;
    kp->len++;
}

//删除一位
static void keypad_input_del(f_user_keypad_t *kp)
{
    if (kp->len <= 1) {
        kp->value = 0;
        kp->len = 0;
        return;
    }
    kp->value /= 10;
    kp->len--;
}

//获取第 idx 个按键的中心坐标
static void keypad_key_center(int idx, s16 *cx, s16 *cy)
{
    int col = idx % KEYPAD_COLS;
    int row = idx / KEYPAD_COLS;
    *cx = KEYPAD_GRID_LEFT + col * KEYPAD_GRID_STRIDE_X + KEYPAD_KEY_W / 2;
    *cy = KEYPAD_GRID_TOP + row * KEYPAD_GRID_STRIDE_Y + KEYPAD_KEY_H / 2;
}

//创建居中文字
static widget_text_t *keypad_text_create_center(widget_page_t *parent, const char *text,
                                                u32 font, s16 x, s16 y, u16 max_cnt)
{
    widget_text_t *txt = widget_text_create(parent, max_cnt);
    widget_text_set_font(txt, font);
    widget_text_set_color(txt, COLOR_WHITE);
    widget_text_set_autosize(txt, true);
    widget_set_align_center(txt, true);
    widget_text_set(txt, text);
    widget_set_pos(txt, x, y);
    return txt;
}

//创建数字键盘窗体（创建时不能使用 func_cb.f_cb）
compo_form_t *func_user_keypad_form_create(void)
{
    compo_form_t *frm = compo_form_create(true);
    compo_form_set_bg(frm, UI_BUF_WALLPAPER_HOME_BG_IMG_BIN);

    //标题（中文需使用中文字库，系统字体仅支持 ASCII）
    const char *title = (s_keypad_param.title != NULL) ? s_keypad_param.title : "请输入数字";
    keypad_text_create_center(frm->page_body, title, UI_BUF_0FONT_FONT_CH_18_BIN,
                              GUI_SCREEN_CENTER_X, KEYPAD_TITLE_Y, 16);

    //输入显示框背景
    compo_shape_t *disp_bg = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
    compo_shape_set_color(disp_bg, COLOR_WHITE);
    compo_shape_set_alpha(disp_bg, KEYPAD_DISP_ALPHA);
    compo_shape_set_radius(disp_bg, KEYPAD_DISP_RADIUS);
    compo_shape_set_location(disp_bg, GUI_SCREEN_CENTER_X, KEYPAD_DISP_Y, KEYPAD_DISP_W, KEYPAD_DISP_H);

    //输入显示值
    compo_textbox_t *disp = compo_textbox_create(frm, 12);
    compo_setid(disp, COMPO_ID_TXT_DISP);
    compo_textbox_set_align_center(disp, true);
    compo_textbox_set_location(disp, GUI_SCREEN_CENTER_X, KEYPAD_DISP_Y, KEYPAD_DISP_W, KEYPAD_DISP_H);
    compo_textbox_set_font(disp, UI_BUF_0FONT_FONT_NUM_24_BIN);
    compo_textbox_set(disp, "0");

    //按键：圆角背景 + 居中文字，不依赖图像资源
    for (int i = 0; i < KEYPAD_KEY_CNT; i++) {
        s16 cx, cy;
        keypad_key_center(i, &cx, &cy);

        compo_shape_t *bg = compo_shape_create(frm, COMPO_SHAPE_TYPE_RECTANGLE);
        compo_shape_set_color(bg, COLOR_BLACK);
        compo_shape_set_alpha(bg, KEYPAD_KEY_ALPHA);
        compo_shape_set_radius(bg, KEYPAD_KEY_RADIUS);
        compo_shape_set_location(bg, cx, cy, KEYPAD_KEY_W, KEYPAD_KEY_H);

        const keypad_key_t *key = &tbl_keypad_key[i];
        if (key->kind == KEYPAD_KEY_DIGIT) {
            char digit_buf[2] = {0};
            digit_buf[0] = (char)('0' + key->digit);
            keypad_text_create_center(frm->page_body, digit_buf, UI_BUF_0FONT_FONT_NUM_24_BIN,
                                      cx, cy, 4);
        } else if (key->kind == KEYPAD_KEY_DEL) {
            keypad_text_create_center(frm->page_body, "删除", UI_BUF_0FONT_FONT_CH_18_BIN,
                                      cx, cy, 8);
        } else {
            keypad_text_create_center(frm->page_body, "确定", UI_BUF_0FONT_FONT_CH_18_BIN,
                                      cx, cy, 8);
        }
    }

    return frm;
}

//根据触摸坐标命中的按键索引，未命中返回 -1
static int keypad_hit_index(point_t pt)
{
    for (int i = 0; i < KEYPAD_KEY_CNT; i++) {
        s16 cx, cy;
        keypad_key_center(i, &cx, &cy);
        if (pt.x >= cx - KEYPAD_KEY_W / 2 && pt.x <= cx + KEYPAD_KEY_W / 2 &&
            pt.y >= cy - KEYPAD_KEY_H / 2 && pt.y <= cy + KEYPAD_KEY_H / 2) {
            return i;
        }
    }
    return -1;
}

//数字键盘单击
static void func_user_keypad_button_click(void)
{
    f_user_keypad_t *kp = (f_user_keypad_t *)func_cb.f_cb;
    int idx = keypad_hit_index(ctp_get_sxy());
    if (idx < 0) {
        return;
    }

    const keypad_key_t *key = &tbl_keypad_key[idx];
    if (key->kind == KEYPAD_KEY_DIGIT) {
        keypad_input_digit(kp, key->digit);
        keypad_display_refresh(kp);
    } else if (key->kind == KEYPAD_KEY_DEL) {
        keypad_input_del(kp);
        keypad_display_refresh(kp);
    } else if (key->kind == KEYPAD_KEY_OK) {
        if (kp->value >= s_keypad_param.min_val && kp->value <= s_keypad_param.max_val) {
            if (s_keypad_cb) {
                s_keypad_cb(kp->value, true);
            }
            func_back_to();
        }
    }
}

//数字键盘事件处理
static void func_user_keypad_process(void)
{
    func_process();
}

//数字键盘消息处理
static void func_user_keypad_message(size_msg_t msg)
{
    switch (msg) {
    case MSG_CTP_CLICK:
        func_user_keypad_button_click();
        break;

    case KU_BACK:
    case MSG_CTP_SHORT_RIGHT:
        if (s_keypad_cb) {
            s_keypad_cb(0, false);
        }
        func_back_to();
        break;

    case MSG_CTP_SHORT_LEFT:
    case MSG_CTP_SHORT_UP:
    case MSG_CTP_SHORT_DOWN:
    case MSG_QDEC_FORWARD:
    case MSG_QDEC_BACKWARD:
        break;

    default:
        func_message(msg);
        break;
    }
}

//进入数字键盘
void func_user_keypad_enter(void)
{
    func_cb.f_cb = func_zalloc(sizeof(f_user_keypad_t));
    func_cb.frm_main = func_user_keypad_form_create();
    func_cb.flag_sort = false;

    f_user_keypad_t *kp = (f_user_keypad_t *)func_cb.f_cb;
    keypad_init(kp);
    keypad_display_refresh(kp);
}

//退出数字键盘
void func_user_keypad_exit(void)
{
    func_cb.last = FUNC_USER_KEYPAD;
}

//数字键盘页面
void func_user_keypad(void)
{
    printf("%s\n", __func__);
    func_user_keypad_enter();
    while (func_cb.sta == FUNC_USER_KEYPAD) {
        func_user_keypad_process();
        func_user_keypad_message(msg_dequeue());
    }
    func_user_keypad_exit();
}

//打开数字键盘输入页面：结果通过 cb 异步回传
void func_user_keypad_open(const keypad_param_t *param, keypad_result_cb_t cb)
{
    if (param == NULL) {
        return;
    }
    s_keypad_param = *param;
    s_keypad_cb = cb;
    func_switch_to(FUNC_USER_KEYPAD, FUNC_SWITCH_DIRECT);
}
