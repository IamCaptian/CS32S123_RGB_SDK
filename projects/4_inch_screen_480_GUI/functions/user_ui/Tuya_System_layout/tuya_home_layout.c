#include "include.h"
#include "func.h"
#include "func_user_chrome.h"
#include "func_user_time.h"
#include "tuya_home_layout.h"

#if TRACE_EN
#define TUYA_HOME_TRACE(...)            printf(__VA_ARGS__)
#else
#define TUYA_HOME_TRACE(...)
#endif

//---------------- 主页顶部信息区参数(480x480，底部导航栏上方留给键区) ----------------
//布局：时间在上方居中，天气图标与温度左右平行排布在时间下方
#define TUYA_HOME_TIME_Y                78      //顶部大时间中心 Y（字号 76）
#define TUYA_HOME_TIME_FONT             UI_BUF_0FONT_FONT_NUM_72_BIN
#define TUYA_HOME_WEATHER_X             (GUI_SCREEN_CENTER_X - 70)  //天气图标中心 X（时间下方左侧）
#define TUYA_HOME_WEATHER_Y             165     //天气图标中心 Y
#define TUYA_HOME_TEMP_X                (GUI_SCREEN_CENTER_X + 40)  //温度文本中心 X（时间下方右侧）
#define TUYA_HOME_TEMP_Y                165     //温度文本中心 Y（与天气图标同一水平线）
#define TUYA_HOME_WEATHER_FONT          UI_BUF_0FONT_WEATHER_FONT_24_BIN  //天气文字字体

//---------------- 各档位下主页按键图标(占位，后续按产品定义替换) ----------------
static const tuya_key_content_t home_content_2key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
};
static const tuya_key_content_t home_content_4key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
};
static const tuya_key_content_t home_content_6key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_READ_BIN },
};
static const tuya_key_content_t home_content_8key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_READ_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
};

//各档位主页按键内容表（BAR/NOBAR 对应键数复用同一组图标，顺序与 tuya_layout_id_e 一致）
static const tuya_key_content_t * const home_content_tbl[TUYA_LAYOUT_CNT] = {
    home_content_2key,      //BAR_2KEY
    home_content_4key,      //BAR_4KEY
    home_content_6key,      //BAR_6KEY
    home_content_8key,      //BAR_8KEY
    home_content_2key,      //NOBAR_2KEY
    home_content_4key,      //NOBAR_4KEY
    home_content_6key,      //NOBAR_6KEY
    home_content_8key,      //NOBAR_8KEY
};
static const u8 home_content_cnt_tbl[TUYA_LAYOUT_CNT] = { 2, 4, 6, 8, 2, 4, 6, 8 };

//主页顶部时间+天气区句柄（仅 2 键档位显示）
typedef struct {
    widget_icon_t *weather;
    widget_text_t *temp;
} tuya_home_header_t;
static tuya_home_header_t home_header;
static user_time_view_t home_time;          //主页大时间句柄(预览窗体未注册时也需控制显隐)
static tuya_layout_id_e home_layout_id = TUYA_LAYOUT_NOBAR_2KEY;   //TODO: 后续改为从 NVS 读取

//主页当前选择的布局档位
static const tuya_layout_t *home_layout_get(void)
{
    return tuya_layout_get(home_layout_id);
}

//按主页当前档位刷新主页键控件池
static void tuya_home_view_refresh(void)
{
    const tuya_layout_t *L = home_layout_get();
    tuya_layout_view_use(L->id);
    tuya_layout_view_refresh(home_content_tbl[L->id], home_content_cnt_tbl[L->id]);
}

//页面 chrome 与顶部区显隐刷新：
//- 底部导航栏：BAR 档位显示，NOBAR 档位隐藏
//- 顶部大时间+天气：仅 2 键档位显示，4/6/8 键隐藏（顶部小时间始终显示）
static void tuya_home_header_refresh(void)
{
    const tuya_layout_t *L = home_layout_get();
    bool show = (L->key_cnt == 2);
     //是否隐藏导航条
    //底部导航栏显隐跟档位 BAR/NOBAR 走
    func_user_page_navbar_set_visible(L->has_navbar);

    //直接操作当前窗体的大时间控件句柄（预览窗体未注册时同样生效）
    func_user_time_view_set_visible(&home_time, show);

    if (home_header.weather) {
        widget_set_visible(home_header.weather, show);
    }
    if (home_header.temp) {
        widget_set_visible(home_header.temp, show);
    }
}

//创建涂鸦版本主页窗体
compo_form_t *tuya_home_form_create(void)
{
    //复用公共页面框架：背景 + 底部导航栏 + 顶部小时间
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_HOME);

    //顶部大时间（仅 2 键档位显示）
    func_user_time_view_create(&home_time, frm->page_body,
                               TUYA_HOME_TIME_FONT, TUYA_HOME_TIME_Y, true);

    //天气图标 + 温度（仅 2 键档位显示）
    widget_icon_t *weather = widget_icon_create(frm->page_body, UI_BUF_WEATHER_ICON_WEATHER_SUNNY_BIN);
    widget_set_pos(weather, TUYA_HOME_WEATHER_X, TUYA_HOME_WEATHER_Y);

    widget_text_t *temp = widget_text_create(frm->page_body, 8);
    widget_text_set_font(temp, TUYA_HOME_WEATHER_FONT);
    widget_text_set_autosize(temp, true);
    widget_set_align_center(temp, true);
    widget_text_set_color(temp, COLOR_WHITE);
    widget_text_set(temp, "多云26°C");
    widget_set_pos(temp, TUYA_HOME_TEMP_X, TUYA_HOME_TEMP_Y);

    home_header.weather = weather;
    home_header.temp = temp;

    //按键控件池 + 按当前档位布局
    tuya_layout_view_create(frm->page_body);
    tuya_home_view_refresh();
    tuya_home_header_refresh();

    return frm;
}

//主页当前选择的布局档位
const tuya_layout_t *tuya_home_layout_current(void)
{
    return home_layout_get();
}

//主页当前档位是否显示底部导航栏(空调/新风/地暖等页面跟随此判定)
bool tuya_home_layout_navbar_enabled(void)
{
    return home_layout_get()->has_navbar;
}

//热切换主页布局档位(仅主页生效)
bool tuya_home_layout_switch(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return false;
    }
    home_layout_id = id;
    tuya_home_view_refresh();
    tuya_home_header_refresh();
    return true;
}

//更新主页布局档位(不在主页时仅记录，进入主页时生效)
void tuya_home_layout_set(tuya_layout_id_e id)
{
    if (id < TUYA_LAYOUT_CNT) {
        home_layout_id = id;
    }
}

//从任意任务请求切换布局：投递事件，由 UI 线程执行实际切换
void tuya_home_layout_request(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return;
    }
    msg_enqueue((u16)(EVT_TUYA_LAYOUT_SWITCH_BASE + id));
}

//主页按键/触摸消息处理
bool tuya_home_message(size_msg_t msg)
{
    if (msg == MSG_SYS_1S) {
        //主页大时间由本页自行刷新（隐藏时内部跳过）
        func_user_time_view_refresh(&home_time, compo_cb.tm.hour, compo_cb.tm.min,
                                    (compo_cb.tm.sec & 1) == 0);
        return false;
    }

    s16 idx = tuya_layout_message(msg);
    if (idx >= 0) {
        //TODO: 接入涂鸦按键功能派发，当前仅打印占位
        TUYA_HOME_TRACE("tuya home key %d\n", idx);
        return true;
    }
    return false;
}
