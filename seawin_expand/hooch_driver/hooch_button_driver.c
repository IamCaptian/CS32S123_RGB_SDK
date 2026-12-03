#include "hooch_button_driver.h"
#include <driver/gpio.h>
#include <driver/gpio_types.h>
#include "gpio_driver.h"
#include <os/os.h>
#include "sdkconfig.h"
#include "hooch_mailbox.h"

#define BUTTON_GPIO  GPIO_12

/* 按键检测任务配置 */
#define BUTTON_DETECT_TASK_STACK_SIZE  (1024)
#define BUTTON_DETECT_TASK_PRIORITY    (10)

static beken_thread_t button_detect_thread = NULL;

static void hooch_button_send_notice(ipc_notice_event_t index)
{
#if (CONFIG_SYS_CPU0)
	user_cpu0_send_notice_msg(index);
#else
	(void)index;
#endif
}

void user_button_init(void)
{
	os_printf("user_button_init \r\n");
	gpio_dev_unmap(BUTTON_GPIO);
	BK_LOG_ON_ERR(bk_gpio_enable_input(BUTTON_GPIO));
	BK_LOG_ON_ERR(bk_gpio_pull_up(BUTTON_GPIO));
}

unsigned char get_button_state(void)
{
	if (bk_gpio_get_input(BUTTON_GPIO) == 0) {
		return 1;
	}
	return 0;
}


void button_test(void)
{

	if (bk_gpio_get_input(BUTTON_GPIO) == 0) {
		os_printf("key_ok \r\n");
	}

}

/* 按键检测任务函数 */
void button_detect_task(beken_thread_arg_t arg)
{
	unsigned char last_state = 0;
	unsigned char current_state = 0;
	uint8_t click_pending = 0;
	uint8_t long_reported = 0;
	uint32_t press_start_ms = 0;
	uint32_t last_release_ms = 0;
	const uint32_t double_click_window_ms = 300;
	const uint32_t long_press_ms = 3000;
	
	os_printf("[Button Task] Button detect task started\r\n");
	
	while(1)
	{
		uint32_t now_ms = rtos_get_time();

		/* 获取当前按键状态 */
		current_state = get_button_state();
		
		/* 检测按键按下事件（从0变为1） */
		if (current_state == 1 && last_state == 0) {
			press_start_ms = now_ms;
			long_reported = 0;
		}

		if (current_state == 1 && !long_reported) {
			if ((uint32_t)(now_ms - press_start_ms) >= long_press_ms) {
				hooch_button_send_notice(NOTICE_EVENT_BTN_LONG_PRESS);
				long_reported = 1;
				click_pending = 0;
			}
		}

		if (current_state == 0 && last_state == 1) {
			if (!long_reported) {
				if (click_pending && ((uint32_t)(now_ms - last_release_ms) <= double_click_window_ms)) {
					hooch_button_send_notice(NOTICE_EVENT_BTN_DOUBLE_CLICK);
					click_pending = 0;
				} else {
					click_pending = 1;
					last_release_ms = now_ms;
				}
			}
		}

		if (click_pending && ((uint32_t)(now_ms - last_release_ms) > double_click_window_ms)) {
			hooch_button_send_notice(NOTICE_EVENT_BTN_CLICK);
			click_pending = 0;
		}
		
		last_state = current_state;
		/* 延时20ms，实现简单的消抖 */
		rtos_delay_milliseconds(20);



	}
}

static void special_function(void)
{
	os_printf("special_function \r\n");
}
/* 创建按键检测任务 */
void button_detect_task_create(void)
{
	bk_err_t ret;
	
	ret = rtos_create_thread(&button_detect_thread, 
	                         BUTTON_DETECT_TASK_PRIORITY, 
	                         "button_detect",
	                         button_detect_task, 
	                         BUTTON_DETECT_TASK_STACK_SIZE, 
	                         (beken_thread_arg_t)0);
	if (ret != kNoErr)
	{
		os_printf("[Button Task] Create button detect task failed: %d\r\n", ret);
	}
	else
	{
		os_printf("[Button Task] Create button detect task success\r\n");
	}
}
