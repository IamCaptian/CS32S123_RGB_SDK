#ifndef _HOOCH_VIBRATION_DRIVER_H_
#define _HOOCH_VIBRATION_DRIVER_H_

#include "include.h"

/**
 * @brief 振动马达初始化
 */
void hooch_vibration_init(void);

/**
 * @brief 振动马达反初始化
 */
void hooch_vibration_deinit(void);

/**
 * @brief 振动马达启动
 * @param intensity 振动强度(0-100)，默认100
 * @param duration_ms 振动持续时间(毫秒)，0表示持续振动
 */
void hooch_vibration_start(uint8_t intensity, uint32_t duration_ms);

/**
 * @brief 振动马达停止
 */
void hooch_vibration_stop(void);

/**
 * @brief 设置振动强度
 * @param intensity 振动强度(0-100)
 */
void hooch_vibration_set_intensity(uint8_t intensity);

/**
 * @brief 注册振动马达CLI命令
 */
void hooch_vibration_cli_register(void);

#endif