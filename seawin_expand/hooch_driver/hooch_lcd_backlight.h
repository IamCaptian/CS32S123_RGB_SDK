#ifndef _HOOCH_LCD_BACKLIGHT_H_
#define _HOOCH_LCD_BACKLIGHT_H_

#include "include.h"

/**
 * @brief LCD背光驱动（CS32S123：TM4 PWM + AVSS_LED 电源门控，由 SDK 统一管理）
 */

/**
 * @brief 初始化背光（同步当前亮度，不需要额外配置寄存器）
 */
void hooch_backlight_init(void);

/**
 * @brief 设置背光亮度（PWM占空比），立即生效
 * @param brightness 亮度值0-100，0为全灭，100为全亮
 */
void hooch_backlight_set_brightness(uint8_t brightness);

/**
 * @brief 获取当前亮度
 * @return 当前亮度值0-100
 */
uint8_t hooch_backlight_get_brightness(void);

#endif
