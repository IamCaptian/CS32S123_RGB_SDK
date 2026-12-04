#ifndef _HOOCH_IR_TX_DRIVER_H_
#define _HOOCH_IR_TX_DRIVER_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 红外发射初始化 (PB11, 38kHz 载波)
 *        PB11 的复用功能为 IRTX-G4 / Timer5 PWM3-G5
 */
void user_ir_tx_init(void);

/**
 * @brief 发送指定数量的 38kHz 载波方波后停止
 * @param pulses 载波周期数, 例如 16 表示发送 16 个 38kHz 方波
 */
void user_ir_tx_send_pulses(unsigned int pulses);

#ifdef __cplusplus
}
#endif

#endif
