#ifndef _HOOCH_IIC_DRIVER_H_
#define _HOOCH_IIC_DRIVER_H_

#include <driver/gpio.h>

/**
 * @brief 软件IIC驱动 - GPIO38(SCL), GPIO39(SDA)
 * 参考user_i2c.c实现
 */

#define HOOCH_IIC_SCL_GPIO    GPIO_38
#define HOOCH_IIC_SDA_GPIO    GPIO_39

#define HOOCH_IIC_SDA_IN_MODE   0
#define HOOCH_IIC_SDA_OUT_MODE  1

#define HOOCH_IIC_DELAY()  // 可根据需要添加延时

/**
 * @brief 初始化IIC驱动
 */
bk_err_t hooch_iic_init(void);

/**
 * @brief 反初始化IIC驱动
 */
void hooch_iic_deinit(void);

/**
 * @brief IIC写入数据
 * @param dev_addr 从机地址
 * @param reg_addr 寄存器地址
 * @param data 数据
 */
bk_err_t hooch_iic_write_byte(uint8_t dev_addr, uint8_t reg_addr, uint8_t data);

/**
 * @brief IIC读取数据
 * @param dev_addr 从机地址
 * @param reg_addr 寄存器地址
 * @param data 数据缓冲区
 */
bk_err_t hooch_iic_read_byte(uint8_t dev_addr, uint8_t reg_addr, uint8_t *data);

/**
 * @brief 扫描I2C总线上的设备
 * @param found_addrs 存放找到的地址数组
 * @param max_count 最大地址数量
 * @return 找到的设备数量
 */
int hooch_iic_scan(uint8_t *found_addrs, int max_count);

#endif