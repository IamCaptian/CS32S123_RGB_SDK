#ifndef _TUYA_DEVICE_LAYOUT_H
#define _TUYA_DEVICE_LAYOUT_H

#include "include.h"
#include "tuya_layout_manage.h"

//设备页布局切换事件消息起始值：事件值 = EVT_TUYA_DEVICE_LAYOUT_SWITCH_BASE + 档位ID
#define EVT_TUYA_DEVICE_LAYOUT_SWITCH_BASE  0x218

//创建设备页窗体（4/6/8 键布局，2 键档位按同 BAR/NOBAR 类型回退到 4 键）
compo_form_t *tuya_device_form_create(void);

//设备页按键/触摸消息处理，返回 true 表示已消费
bool tuya_device_message(size_msg_t msg);

//设备页当前实际生效的布局档位(2键档位已按 BAR/NOBAR 回退到 4 键)
const tuya_layout_t *tuya_device_layout_effective(void);

//热切换设备页布局档位：更新设备页档位并立即重排设备页键控件(仅设备页生效)
bool tuya_device_layout_switch(tuya_layout_id_e id);

//更新设备页布局档位(不在设备页时仅记录，进入设备页时生效)
void tuya_device_layout_set(tuya_layout_id_e id);

//从任意任务请求切换设备页布局：投递到 UI 消息队列，由 UI 线程执行
void tuya_device_layout_request(tuya_layout_id_e id);

#endif // _TUYA_DEVICE_LAYOUT_H
