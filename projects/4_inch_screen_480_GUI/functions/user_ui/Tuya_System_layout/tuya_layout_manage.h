#ifndef _TUYA_LAYOUT_MANAGE_H
#define _TUYA_LAYOUT_MANAGE_H

#include "include.h"

//涂鸦版本布局管理：全局档位(2/4/6/8键几何) + 键控件池 + 点击命中判定
#define TUYA_LAYOUT_KEY_MAX             8

//布局切换事件消息起始值：事件值 = EVT_TUYA_LAYOUT_SWITCH_BASE + 档位ID
#define EVT_TUYA_LAYOUT_SWITCH_BASE     0x210

//布局档位(键数 + 是否带底部导航栏 BAR/NOBAR)
typedef enum {
    TUYA_LAYOUT_BAR_2KEY = 0,       //带底部导航栏：2键
    TUYA_LAYOUT_BAR_4KEY,           //带底部导航栏：4键
    TUYA_LAYOUT_BAR_6KEY,           //带底部导航栏：6键
    TUYA_LAYOUT_BAR_8KEY,           //带底部导航栏：8键
    TUYA_LAYOUT_NOBAR_2KEY,         //无底部导航栏：2键
    TUYA_LAYOUT_NOBAR_4KEY,         //无底部导航栏：4键
    TUYA_LAYOUT_NOBAR_6KEY,         //无底部导航栏：6键
    TUYA_LAYOUT_NOBAR_8KEY,         //无底部导航栏：8键
    TUYA_LAYOUT_CNT,
} tuya_layout_id_e;

//按键外观状态：默认效果 / 按下效果
typedef enum {
    TUYA_KEY_STATE_RELEASE = 0,
    TUYA_KEY_STATE_PRESS,
    TUYA_KEY_STATE_CNT,
} tuya_key_state_e;

//键槽：某个布局下单个按键的几何与底图
typedef struct {
    s16 x, y;                           //键中心坐标
    s16 w, h;                           //键尺寸(同时作为触摸区)
    u32 bg[TUYA_KEY_STATE_CNT];         //[RELEASE]=默认效果底图, [PRESS]=按下效果底图
    u8 alpha;                           //底图透明度
} tuya_key_slot_t;

//布局档位：只描述键怎么摆及是否带底部导航栏，不管页面内容
typedef struct {
    tuya_layout_id_e id;
    const char *name;
    u8 key_cnt;
    bool has_navbar;                    //true=BAR(显示底部导航栏), false=NOBAR(隐藏)
    const tuya_key_slot_t *keys;
    bool key_horizontal;                //true=图标居左、名称/状态文字居右; false=图标在上、文字在下
} tuya_layout_t;

//按键内容：由具体页面按档位提供(图标、图标下方汉字、状态指示文本等)
typedef struct {
    u32 icon_res;                       //图标资源, 0=不显示图标
    const char *text;                   //图标下方汉字，NULL 则默认显示"开关"
    const char *status;                 //状态指示文本(最下方)，NULL 则默认显示"场景"
} tuya_key_content_t;

//键控件句柄组
typedef struct {
    widget_icon_t *bg;
    widget_icon_t *icon;
    widget_text_t *label;               //图标下方汉字
    widget_text_t *status;              //最下方状态指示文本
} tuya_key_widget_t;

//页面键控件池状态快照(切页预览窗体创建前保存，销毁后恢复)
typedef struct {
    tuya_key_widget_t key[TUYA_LAYOUT_KEY_MAX];
    tuya_layout_id_e view_id;
} tuya_layout_view_state_t;

//---------------- 涂鸦 480x480 键位几何公共参数 ----------------
//所有键底图宽 210，2 列排布：左列中心 135，右列中心 345
#define TUYA_KEY_W                      210
#define TUYA_KEY_COL_LEFT               135
#define TUYA_KEY_COL_RIGHT              345

//2键/4键底图高度 166，6键 107，8键 77（与 TUYA_BAR_*_BTN_BG_* 资源尺寸一致）
#define TUYA_KEY_H_4ROW                 166
#define TUYA_KEY_H_6KEY                 107
#define TUYA_KEY_H_8KEY                 77

//NOBAR 版(无底部导航栏)底图高度：FOUR 196，SIX 127，EIGHT 92（与 TUYA_NOBAR_*_BTN_BG_* 资源尺寸一致）
//NOBAR 2键与4键共用 NOBAR/FOUR 底图
#define TUYA_KEY_H_NOBAR_FOUR           196
#define TUYA_KEY_H_NOBAR_SIX            127
#define TUYA_KEY_H_NOBAR_8KEY           92

//---------------- 主页(home)布局定义：每个档位一个 .c 文件 ----------------
extern const tuya_layout_t tuya_home_layout_bar_2key;
extern const tuya_layout_t tuya_home_layout_bar_4key;
extern const tuya_layout_t tuya_home_layout_bar_6key;
extern const tuya_layout_t tuya_home_layout_bar_8key;
extern const tuya_layout_t tuya_home_layout_nobar_2key;
extern const tuya_layout_t tuya_home_layout_nobar_4key;
extern const tuya_layout_t tuya_home_layout_nobar_6key;
extern const tuya_layout_t tuya_home_layout_nobar_8key;

//按档位 ID 获取布局描述，id 越界返回 NULL
const tuya_layout_t *tuya_layout_get(tuya_layout_id_e id);

//绑定当前页面实际渲染使用的档位(各页面档位独立，由页面在刷新控件前调用)
void tuya_layout_view_use(tuya_layout_id_e id);

//在指定父页面创建键控件池(最多 8 键，初始全部隐藏)
void tuya_layout_view_create(widget_page_t *parent);

//清除键控件池句柄（页面窗体销毁时调用，避免悬空指针）
void tuya_layout_view_destroy(void);

//保存/恢复当前页键控件池与渲染档位(切页预览窗体创建期间避免覆盖当前页状态)
void tuya_layout_view_state_save(tuya_layout_view_state_t *state);
void tuya_layout_view_state_restore(const tuya_layout_view_state_t *state);

//按当前档位和页面内容刷新键控件池的坐标/底图/图标/显隐
void tuya_layout_view_refresh(const tuya_key_content_t *content, u8 content_cnt);

//切换单个按键外观状态(默认效果/按下效果)
void tuya_layout_key_set_state(u8 key_idx, tuya_key_state_e state);

//动态更换单个按键图标(运行时立即生效，icon_res=0 隐藏图标)
//注意：热切换布局档位后按新档位内容表恢复默认图标
void tuya_layout_key_set_icon(u8 key_idx, u32 icon_res);

//动态更换单个按键图标下方汉字(运行时立即生效，NULL 或空串隐藏文字)
void tuya_layout_key_set_text(u8 key_idx, const char *text);

//动态更换单个按键状态指示文本(运行时立即生效，NULL 或空串隐藏文字)
void tuya_layout_key_set_status(u8 key_idx, const char *text);

//动态修改单个按键状态指示文本颜色(运行时立即生效，如 COLOR_WHITE / COLOR_GREEN)
void tuya_layout_key_set_status_color(u8 key_idx, u16 color);

//点击命中判定：返回键索引，-1 表示未命中
s16 tuya_layout_hit_key(s16 x, s16 y);

//按键消息处理：维护按下效果，抬起命中返回键索引(>=0)，否则 -1
s16 tuya_layout_message(size_msg_t msg);

#endif // _TUYA_LAYOUT_MANAGE_H
