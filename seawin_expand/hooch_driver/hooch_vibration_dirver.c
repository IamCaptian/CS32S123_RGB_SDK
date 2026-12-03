#include "hooch_vibration_dirver.h"

/*
 * CS32S123 振动马达使用 TMR3(TM3) 的 PWM 通道：
 *   PG_MOTOR_TMR3 -> TM3 PWM0（马达电源门控 PG 输出）
 * TM3 PWM0 也可复用到 PE10/PE12/PE14，硬件改板时只需改这里的宏。
 */
#define VIBRATION_PWM_GPIO   PG_MOTOR_TMR3
#define VIBRATION_FREQ_HZ    250  /* 振动马达一般用低频 200-300Hz */

/* bsp_pwm.c 中已实现，但 bsp_pwm.h 未导出该原型 */
extern bool bsp_pwm_freq_set(pwm_gpio gpio, u32 freq);

static bool s_vibration_inited = false;
static bool s_vibration_running = false;

void hooch_vibration_init(void)
{
    if (s_vibration_inited) {
        return;
    }

    /* 配置 TM3 的 PWM 频率，并先关闭输出 */
    bsp_pwm_freq_set(VIBRATION_PWM_GPIO, VIBRATION_FREQ_HZ);
    bsp_pwm_disable(VIBRATION_PWM_GPIO);

    s_vibration_inited = true;
    s_vibration_running = false;
    printf("Vibration driver init OK, TM3 PWM0, freq=%dHz\r\n", VIBRATION_FREQ_HZ);
}

void hooch_vibration_deinit(void)
{
    if (!s_vibration_inited) {
        return;
    }

    hooch_vibration_stop();
    bsp_pwm_disable(VIBRATION_PWM_GPIO);

    s_vibration_inited = false;
    s_vibration_running = false;
}

void hooch_vibration_start(uint8_t intensity, uint32_t duration_ms)
{
    if (!s_vibration_inited) {
        hooch_vibration_init();
    }

    /* 限制强度范围 */
    if (intensity > 100) {
        intensity = 100;
    }

    if (intensity == 0) {
        hooch_vibration_stop();
        return;
    }

    /* 配置占空比并启动 TM3 PWM 输出 */
    bsp_pwm_duty_set(VIBRATION_PWM_GPIO, intensity, false);
    s_vibration_running = true;

    // os_printf("Vibration start: intensity=%d%%, duration=%ums\r\n", intensity, duration_ms);
}

void hooch_vibration_stop(void)
{
    if (!s_vibration_inited || !s_vibration_running) {
        return;
    }

    bsp_pwm_disable(VIBRATION_PWM_GPIO);
    s_vibration_running = false;
    // os_printf("Vibration stop\r\n");
}

void hooch_vibration_set_intensity(uint8_t intensity)
{
    if (!s_vibration_inited) {
        return;
    }

    if (intensity > 100) {
        intensity = 100;
    }

    if (intensity == 0) {
        hooch_vibration_stop();
        return;
    }

    bsp_pwm_duty_set(VIBRATION_PWM_GPIO, intensity, false);
    s_vibration_running = true;
}
