#ifndef _HOOCH_IR_TX_DRIVER_H_
#define _HOOCH_IR_TX_DRIVER_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化硬件红外发射（PB11 / IRTX-G4，38kHz 载波）
 */
void user_ir_tx_init(void);

/**
 * @brief 发送指定个数的 38kHz 载波周期后停止（同步，返回时已发完）
 * @param pulses 载波周期数，例如 16 表示 16 个 38kHz 方波（约 420us）
 */
void user_ir_tx_send_pulses(unsigned int pulses);

/**
 * @brief 发送一次 38kHz 脉冲串（16 个周期，约 420us），调用一次发一次
 */
void user_ir_tx_send_once(void);

#ifdef __cplusplus
}
#endif

#endif
