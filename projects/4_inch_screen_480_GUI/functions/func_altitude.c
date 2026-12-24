#include "include.h"
#include "func.h"
#include "user_ui/func_user_fresh.h"
#include "user_ui/func_user_chrome.h"

//创建新风窗体（原海拔页面已被用户新风页面替代）
compo_form_t *func_altitude_form_create(void)
{
    return func_user_fresh_form_create();
}

//新风功能事件处理
static void func_altitude_process(void)
{
    func_process();                                  //刷新UI
}

//新风功能消息处理
static void func_altitude_message(size_msg_t msg)
{
    if (func_user_page_message(USER_PAGE_FRESH, msg)) {
        return;
    }
    func_message(msg);
}

//进入新风功能
void func_altitude_enter(void)
{
    func_cb.frm_main = func_altitude_form_create();
}

//退出新风功能
void func_altitude_exit(void)
{
    func_cb.last = FUNC_ALTITUDE;
}

//新风功能
void func_altitude(void)
{
    printf("%s\n", __func__);
    func_altitude_enter();
    while (func_cb.sta == FUNC_ALTITUDE) {
        func_altitude_process();
        func_altitude_message(msg_dequeue());
    }
    func_altitude_exit();
}
