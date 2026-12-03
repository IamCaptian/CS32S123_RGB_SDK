#include "hooch_lcd_backlight.h"

/*
 * CS32S123 的背光不由普通 GPIO/PWM 引脚输出：
 *   PORT_TFT_BL = PG_BL_TMR4  ->  TM4 PWM 调制 AVSS_LED（背光电源门控脚）
 * 屏驱动 tft_360_jd9855_set_brightness() 里最终调用的就是
 *   bsp_pwm_duty_set(PORT_TFT_BL, duty, false)
 * 这里直接用 SDK 的公共接口 lcd_drv_set_brightness()，由它分发到当前屏驱动。
 */
static uint8_t s_current_brightness = 0;

void hooch_backlight_init(void)
{
    /* 背光的 PWM(TM4) 和上电点亮时序由 SDK GUI 统一管理，
     * 首次刷屏后 tft.c 的 tft_bglight_frist_set_check() 会按
     * GUI_DEFAULT_BK 点亮，这里只同步一下软件记录的亮度值。 */
    s_current_brightness = GUI_DEFAULT_BK;
}

void hooch_backlight_set_brightness(uint8_t brightness)
{
    if (brightness > 100) {
        brightness = 100;
    }

    s_current_brightness = brightness;

    /* 0 -> 占空比 0（灭）；100 -> 100%（全亮）；其余按比例输出 PWM */
    lcd_drv_set_brightness(brightness);
}

uint8_t hooch_backlight_get_brightness(void)
{
    return s_current_brightness;
}
