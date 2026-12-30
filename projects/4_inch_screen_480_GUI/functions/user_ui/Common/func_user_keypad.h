#ifndef _FUNC_USER_KEYPAD_H
#define _FUNC_USER_KEYPAD_H

#include "include.h"

//数字键盘参数
typedef struct {
    const char *title;          //标题文字，NULL 时使用默认标题
    u8 max_len;                 //最大输入位数(1~9)
    u32 min_val;                //允许的最小值
    u32 max_val;                //允许的最大值
    u32 init_val;               //初始值
} keypad_param_t;

//键盘结果回调：confirmed 为 true 时 value 有效，false 表示取消
typedef void (*keypad_result_cb_t)(u32 value, bool confirmed);

//打开数字键盘输入页面：调用方必须是标准 FUNC_* 页面，结果通过 cb 异步回传
void func_user_keypad_open(const keypad_param_t *param, keypad_result_cb_t cb);

#endif // _FUNC_USER_KEYPAD_H
