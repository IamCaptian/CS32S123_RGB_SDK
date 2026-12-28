#include "include.h"
#include "func.h"
#include "user_ui/func_user_floorheat.h"
#include "user_ui/func_user_chrome.h"

//创建地暖窗体（沿用原活动记录任务号 FUNC_ACTIVITY）
compo_form_t *func_floorheat_form_create(void)
{
    return func_user_floorheat_form_create();
}

//地暖功能事件处理
static void func_floorheat_process(void)
{
    func_process();                                  //刷新UI
}

//地暖功能消息处理
static void func_floorheat_message(size_msg_t msg)
{
    if (func_user_page_message(USER_PAGE_FLOORHEAT, msg)) {
        return;
    }
    func_message(msg);
}

//进入地暖功能
void func_floorheat_enter(void)
{
    func_cb.frm_main = func_floorheat_form_create();
}

//退出地暖功能
void func_floorheat_exit(void)
{
    func_cb.last = FUNC_ACTIVITY;
}

//地暖功能
void func_floorheat(void)
{
    printf("%s\n", __func__);
    func_floorheat_enter();
    while (func_cb.sta == FUNC_ACTIVITY) {
        func_floorheat_process();
        func_floorheat_message(msg_dequeue());
    }
    func_floorheat_exit();
}
