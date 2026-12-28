#include "include.h"
#include "func.h"
#include "func_user_chrome.h"
#include "tuya_device_layout.h"

#if TRACE_EN
#define TUYA_DEVICE_TRACE(...)          printf(__VA_ARGS__)
#else
#define TUYA_DEVICE_TRACE(...)
#endif

//---------------- 各档位设备页按键图标(占位，后续按产品定义替换) ----------------
static const tuya_key_content_t device_content_4key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_READ_BIN },
};
static const tuya_key_content_t device_content_6key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_READ_BIN },
};
static const tuya_key_content_t device_content_8key[] = {
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_LED_ON_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_VIDEO_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_AWAY_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_READ_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_CURTAIN_BIN },
    { UI_BUF_HOME_ICON_HOME_ICON_HOME_BIN },
};

//各档位设备页按键内容表(顺序与 tuya_layout_id_e 一致；设备页不支持 2 键，对应项不会生效)
static const tuya_key_content_t * const device_content_tbl[TUYA_LAYOUT_CNT] = {
    device_content_4key,    //BAR_2KEY(实际回退到 BAR_4KEY)
    device_content_4key,    //BAR_4KEY
    device_content_6key,    //BAR_6KEY
    device_content_8key,    //BAR_8KEY
    device_content_4key,    //NOBAR_2KEY(实际回退到 NOBAR_4KEY)
    device_content_4key,    //NOBAR_4KEY
    device_content_6key,    //NOBAR_6KEY
    device_content_8key,    //NOBAR_8KEY
};
static const u8 device_content_cnt_tbl[TUYA_LAYOUT_CNT] = { 4, 4, 6, 8, 4, 4, 6, 8 };

//设备页不支持的 2 键档位回退表：同 BAR/NOBAR 类型回退到 4 键
static const tuya_layout_id_e device_fallback_tbl[TUYA_LAYOUT_CNT] = {
    TUYA_LAYOUT_BAR_4KEY,   //BAR_2KEY
    TUYA_LAYOUT_BAR_4KEY,   //BAR_4KEY
    TUYA_LAYOUT_BAR_6KEY,   //BAR_6KEY
    TUYA_LAYOUT_BAR_8KEY,   //BAR_8KEY
    TUYA_LAYOUT_NOBAR_4KEY, //NOBAR_2KEY
    TUYA_LAYOUT_NOBAR_4KEY, //NOBAR_4KEY
    TUYA_LAYOUT_NOBAR_6KEY, //NOBAR_6KEY
    TUYA_LAYOUT_NOBAR_8KEY, //NOBAR_8KEY
};

static tuya_layout_id_e device_layout_id = TUYA_LAYOUT_NOBAR_4KEY;  //TODO: 后续改为从 NVS 读取

//设备页当前实际生效的布局档位(2键档位已按 BAR/NOBAR 回退到 4 键)
const tuya_layout_t *tuya_device_layout_effective(void)
{
    return tuya_layout_get(device_fallback_tbl[device_layout_id]);
}

//按当前全局档位刷新设备页键控件池与底部导航栏显隐
static void tuya_device_view_refresh(void)
{
    const tuya_layout_t *L = tuya_device_layout_effective();
    tuya_layout_id_e eid = L->id;

    tuya_layout_view_use(eid);
    tuya_layout_view_refresh(device_content_tbl[eid], device_content_cnt_tbl[eid]);
    func_user_page_navbar_set_visible(L->has_navbar);
}

//创建设备页窗体
compo_form_t *tuya_device_form_create(void)
{
    //复用公共页面框架：背景 + 底部导航栏 + 顶部小时间
    compo_form_t *frm = func_user_page_form_create(USER_PAGE_DEVICE);

    //按键控件池 + 按当前档位布局
    tuya_layout_view_create(frm->page_body);
    tuya_device_view_refresh();

    return frm;
}

//热切换设备页布局档位(仅设备页生效)
bool tuya_device_layout_switch(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return false;
    }
    device_layout_id = id;
    tuya_device_view_refresh();
    return true;
}

//更新设备页布局档位(不在设备页时仅记录，进入设备页时生效)
void tuya_device_layout_set(tuya_layout_id_e id)
{
    if (id < TUYA_LAYOUT_CNT) {
        device_layout_id = id;
    }
}

//从任意任务请求切换设备页布局：投递事件，由 UI 线程执行实际切换
void tuya_device_layout_request(tuya_layout_id_e id)
{
    if (id >= TUYA_LAYOUT_CNT) {
        return;
    }
    msg_enqueue((u16)(EVT_TUYA_DEVICE_LAYOUT_SWITCH_BASE + id));
}

//设备页按键/触摸消息处理
bool tuya_device_message(size_msg_t msg)
{
    s16 idx = tuya_layout_message(msg);
    if (idx >= 0) {
        //TODO: 接入设备页按键功能派发，当前仅打印占位
        TUYA_DEVICE_TRACE("tuya device key %d\n", idx);
        return true;
    }
    return false;
}
