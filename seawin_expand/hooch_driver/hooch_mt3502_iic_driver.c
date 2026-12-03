#include "hooch_mt3502_iic_driver.h"
#include <driver/gpio.h>
#include <driver/gpio_types.h>
#include "gpio_driver.h"
#include "gpio_map.h"

gpio_config_t user_i2c_scl = {0};
gpio_config_t user_i2c_sda = {0};
#define USER_IIC_SDA_IN_MODE  0
#define USER_IIC_SDA_OUT_MODE 1
/**
 * @brief IIC初始化
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_init(void)
{
	gpio_dev_unmap(GPIO_42);
	gpio_dev_unmap(GPIO_43);
	user_i2c_scl.io_mode = GPIO_OUTPUT_ENABLE;
	user_i2c_scl.func_mode = GPIO_SECOND_FUNC_DISABLE;
	user_i2c_scl.pull_mode = GPIO_PULL_UP_EN;
	user_i2c_sda.io_mode = GPIO_OUTPUT_ENABLE;
	user_i2c_sda.func_mode = GPIO_SECOND_FUNC_DISABLE;
	user_i2c_sda.pull_mode = GPIO_PULL_UP_EN;
	BK_LOG_ON_ERR(bk_gpio_set_config(GPIO_42, &user_i2c_scl));
	BK_LOG_ON_ERR(bk_gpio_set_config(GPIO_43, &user_i2c_sda));
	/*释放i2c总线*/
	bk_gpio_set_output_high(GPIO_43);
	bk_gpio_set_output_high(GPIO_42);
}
/**
 * @brief IIC(SDA)状态切换
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_convert(unsigned char mode)
{
	if (mode == USER_IIC_SDA_IN_MODE)
	{
		user_i2c_sda.io_mode = GPIO_INPUT_ENABLE;
		user_i2c_sda.func_mode = GPIO_SECOND_FUNC_DISABLE;
		user_i2c_sda.pull_mode = GPIO_PULL_UP_EN;
	}
	else if (mode == USER_IIC_SDA_OUT_MODE)
	{
		user_i2c_sda.io_mode = GPIO_OUTPUT_ENABLE;
		user_i2c_sda.func_mode = GPIO_SECOND_FUNC_DISABLE;
		user_i2c_sda.pull_mode = GPIO_PULL_UP_EN;
	}
	BK_LOG_ON_ERR(bk_gpio_set_config(GPIO_43, &user_i2c_sda));
}
/**
 * @brief IIC起始信号
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_start(void)
{
	user_i2c_convert(USER_IIC_SDA_OUT_MODE);
	bk_gpio_set_output_high(GPIO_43);
	bk_gpio_set_output_high(GPIO_42);
	bk_gpio_set_output_low(GPIO_43);
	bk_gpio_set_output_low(GPIO_42);
}
/**
 * @brief IIC停止信号
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_stop(void)
{
	user_i2c_convert(USER_IIC_SDA_OUT_MODE);
	bk_gpio_set_output_low(GPIO_42);
	bk_gpio_set_output_low(GPIO_43);
	bk_gpio_set_output_high(GPIO_42);
	bk_gpio_set_output_high(GPIO_43);
}

/**
 * @brief IIC写一个数据
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_write(unsigned char data)
{
	unsigned char i;
	user_i2c_convert(USER_IIC_SDA_OUT_MODE);
	for (i = 0; i < 8; i++)
	{
		if ((data & 0x80) == 0x80)
		{
			bk_gpio_set_output_high(GPIO_43);
		}
		else
		{
			bk_gpio_set_output_low(GPIO_43);
		}
		bk_gpio_set_output_high(GPIO_42);
		bk_gpio_set_output_low(GPIO_42);
		data = data << 1;
	}
}
/**
 * @brief IIC读数据
 * @param NULL
 * @note NULL
 * @warning NULL
 */
unsigned char user_i2c_read(void)
{
	unsigned char i;
	unsigned char data = 0;
	bk_gpio_set_output_low(GPIO_42);
	bk_gpio_set_output_high(GPIO_43);

	user_i2c_convert(USER_IIC_SDA_IN_MODE);
	for (i = 0; i < 8; i++)
	{
		data = data << 1;
		bk_gpio_set_output_high(GPIO_42);
		if (bk_gpio_get_input(GPIO_43) == 1)
		{
			data = data | 0x01;
		}
		bk_gpio_set_output_low(GPIO_42);
	}
	return data;
}
/**
 * @brief IIC等待应答
 * @param NULL
 * @note NULL
 * @warning NULL
 */
unsigned char user_i2c_wait_ack(unsigned int wait_time)
{
	bk_gpio_set_output_low(GPIO_42);
	user_i2c_convert(USER_IIC_SDA_IN_MODE);
	bk_gpio_set_output_high(GPIO_42);
	// rtos_delay_milliseconds(1);
	while (wait_time)
	{
		if (bk_gpio_get_input(GPIO_43) == 0)
		{
			break;
		}
		wait_time--;
	}
	bk_gpio_set_output_low(GPIO_42);
	return wait_time;
}
/**
 * @brief IIC应答
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_ack(unsigned char ack)
{
	bk_gpio_set_output_low(GPIO_42);
	user_i2c_convert(USER_IIC_SDA_OUT_MODE);
	if (ack == 1)
	{
		bk_gpio_set_output_low(GPIO_43);
	}
	else
	{
		bk_gpio_set_output_high(GPIO_43);
	}
	bk_gpio_set_output_high(GPIO_42);
}
/**
 * @brief IIC持续
 * @param NULL
 * @note NULL
 * @warning NULL
 */
void user_i2c_continue(void)
{
	bk_gpio_set_output_low(GPIO_42);
	bk_gpio_set_output_high(GPIO_42);
}