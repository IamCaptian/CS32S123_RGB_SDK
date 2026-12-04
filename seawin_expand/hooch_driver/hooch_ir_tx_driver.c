#include "include.h"
#include "hooch_ir_tx_driver.h"

/*
 * 红外发射驱动
 * 引脚: PB11 (复用功能 IRTX-G4, 同时是 Timer5 PWM3-G5)
 * 波形: 38kHz 方波, 占空比 50%
 *
 * 说明: 本 SDK 只给出了 IRTXCON/IRTXPEND/IRDMACON 的地址, 没有寄存器位定义,
 *       无法可靠配置硬件 IRTX 模块, 因此这里用 PB11 的 Timer5 PWM3-G5 硬件
 *       PWM 产生 38kHz 载波(同一根引脚), 由软件控制发送的载波周期数。
 *
 * 注意: Timer5 的 PWM0~PWM5 共用同一个周期寄存器 TMR5PR, 频率只能一致,
 *       只有占空比(TMR5DUTYx)各自独立。若其它功能也用 Timer5 的 PWM 通道
 *       且需要不同频率, 改这里的频率会把那些通道一起改掉, 需改用别的定时器
 *       通道或硬件 IRTX 模块。
 */

#define IR_TX_PIN       GPIO_PB11
#define IR_TX_FREQ      38000
#define IR_TX_DUTY      50
/* 1 个 38kHz 周期约 26.316us, 用 1000/38 计算整数微秒数(四舍五入) */
#define IR_TX_US(p)     (((p) * 1000UL + 19) / 38)

void user_ir_tx_init(void)
{
    /* 频率 38kHz, 占空比先设为 0, 引脚保持低电平不发射 */
    bsp_pwm_freq_set(IR_TX_PIN, IR_TX_FREQ);
    bsp_pwm_duty_set(IR_TX_PIN, 0, false);
}

void user_ir_tx_send_pulses(unsigned int pulses)
{
    if (pulses == 0) {
        return;
    }
    if (pulses > 100000) {
        pulses = 100000;
    }

    bsp_pwm_freq_set(IR_TX_PIN, IR_TX_FREQ);

    /* 从周期起点开始, 保证输出完整的载波周期 */
    TMR5CNT = 0;
    bsp_pwm_duty_set(IR_TX_PIN, IR_TX_DUTY, false);

    delay_us(IR_TX_US(pulses));

    /* 关闭载波输出, 引脚回到低电平 */
    bsp_pwm_duty_set(IR_TX_PIN, 0, false);
}
