#ifndef _HOOCH_BUTTON_DRIVER_H_
#define _HOOCH_BUTTON_DRIVER_H_

#include <driver/gpio_types.h>

void user_button_init(void);
unsigned char get_button_state(void);
void button_detect_task_create(void);

#endif