#include "hooch_iic_driver.h"
#include <components/system.h>
#include <os/os.h>
#include "gpio_map.h"
#include "gpio_driver.h"

static gpio_config_t s_iic_scl_cfg = {0};
static gpio_config_t s_iic_sda_cfg = {0};
static bool s_iic_initialized = false;

/* IIC延时，用于适配不同速度的设备 */
#define IIC_DELAY()  do { for(volatile int i = 0; i < 10; i++); } while(0)

/**
 * @brief IIC初始化
 */
bk_err_t hooch_iic_init(void)
{
    if (s_iic_initialized) {
        return BK_OK;
    }

    //os_printf("[IIC] Init start, SCL=%d, SDA=%d\r\n", HOOCH_IIC_SCL_GPIO, HOOCH_IIC_SDA_GPIO);

    gpio_dev_unmap(HOOCH_IIC_SCL_GPIO);
    gpio_dev_unmap(HOOCH_IIC_SDA_GPIO);

    s_iic_scl_cfg.io_mode = GPIO_OUTPUT_ENABLE;
    s_iic_scl_cfg.func_mode = GPIO_SECOND_FUNC_DISABLE;
    s_iic_scl_cfg.pull_mode = GPIO_PULL_UP_EN;

    s_iic_sda_cfg.io_mode = GPIO_OUTPUT_ENABLE;
    s_iic_sda_cfg.func_mode = GPIO_SECOND_FUNC_DISABLE;
    s_iic_sda_cfg.pull_mode = GPIO_PULL_UP_EN;

    BK_LOG_ON_ERR(bk_gpio_set_config(HOOCH_IIC_SCL_GPIO, &s_iic_scl_cfg));
    BK_LOG_ON_ERR(bk_gpio_set_config(HOOCH_IIC_SDA_GPIO, &s_iic_sda_cfg));

    /* 释放I2C总线 */
    bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);
    bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);

    s_iic_initialized = true;
   // os_printf("[IIC] Init done\r\n");
    return BK_OK;
}

/**
 * @brief 反初始化IIC驱动
 */
void hooch_iic_deinit(void)
{
    if (!s_iic_initialized) {
        return;
    }
    s_iic_initialized = false;
}

/**
 * @brief IIC(SDA)状态切换
 * @param mode 0=输入模式, 1=输出模式
 */
static void hooch_iic_sda_mode(unsigned char mode)
{
    if (mode == HOOCH_IIC_SDA_IN_MODE) {
        s_iic_sda_cfg.io_mode = GPIO_INPUT_ENABLE;
        s_iic_sda_cfg.func_mode = GPIO_SECOND_FUNC_DISABLE;
        s_iic_sda_cfg.pull_mode = GPIO_PULL_UP_EN;
    } else if (mode == HOOCH_IIC_SDA_OUT_MODE) {
        s_iic_sda_cfg.io_mode = GPIO_OUTPUT_ENABLE;
        s_iic_sda_cfg.func_mode = GPIO_SECOND_FUNC_DISABLE;
        s_iic_sda_cfg.pull_mode = GPIO_PULL_UP_EN;
    }
    BK_LOG_ON_ERR(bk_gpio_set_config(HOOCH_IIC_SDA_GPIO, &s_iic_sda_cfg));
}

/**
 * @brief IIC起始信号
 */
static void hooch_iic_start(void)
{
    hooch_iic_sda_mode(HOOCH_IIC_SDA_OUT_MODE);
    bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);
    bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);
    IIC_DELAY();
    bk_gpio_set_output_low(HOOCH_IIC_SDA_GPIO);
    IIC_DELAY();
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
}

/**
 * @brief IIC停止信号
 */
static void hooch_iic_stop(void)
{
    hooch_iic_sda_mode(HOOCH_IIC_SDA_OUT_MODE);
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
    bk_gpio_set_output_low(HOOCH_IIC_SDA_GPIO);
    bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);
    IIC_DELAY();
    bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);
    IIC_DELAY();
}

/**
 * @brief IIC写一个字节
 * @param data 要写入的数据
 */
static void hooch_iic_send_byte(unsigned char data)
{
    unsigned char i;
    hooch_iic_sda_mode(HOOCH_IIC_SDA_OUT_MODE);
    for (i = 0; i < 8; i++) {
        if ((data & 0x80) == 0x80) {
            bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);
        } else {
            bk_gpio_set_output_low(HOOCH_IIC_SDA_GPIO);
        }
        IIC_DELAY();
        bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);
        IIC_DELAY();
        bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
        data = data << 1;
    }
}

/**
 * @brief IIC读一个字节
 * @param send_ack 是否发送ACK (1=ACK, 0=NACK)
 * @return 读取的数据
 */
static unsigned char hooch_iic_recv_byte(unsigned char send_ack)
{
    unsigned char i;
    unsigned char data = 0;
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
    bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);

    hooch_iic_sda_mode(HOOCH_IIC_SDA_IN_MODE);
    for (i = 0; i < 8; i++) {
        data = data << 1;
        bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);
        IIC_DELAY();
        if (bk_gpio_get_input(HOOCH_IIC_SDA_GPIO) == 1) {
            data = data | 0x01;
        }
        bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
        IIC_DELAY();
    }

    /* 发送ACK/NACK */
    hooch_iic_sda_mode(HOOCH_IIC_SDA_OUT_MODE);
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
    IIC_DELAY();
    if (send_ack == 1) {
        bk_gpio_set_output_low(HOOCH_IIC_SDA_GPIO);
    } else {
        bk_gpio_set_output_high(HOOCH_IIC_SDA_GPIO);
    }
    bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);
    IIC_DELAY();

    return data;
}

/**
 * @brief IIC等待应答
 * @param wait_time 超时时间
 * @return 0=应答成功, 非0=超时
 */
static unsigned char hooch_iic_wait_ack(unsigned int wait_time)
{
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);
    hooch_iic_sda_mode(HOOCH_IIC_SDA_IN_MODE);
    bk_gpio_set_output_high(HOOCH_IIC_SCL_GPIO);

    while (wait_time) {
        if (bk_gpio_get_input(HOOCH_IIC_SDA_GPIO) == 0) {
            break;
        }
        wait_time--;
    }
    bk_gpio_set_output_low(HOOCH_IIC_SCL_GPIO);

    return (unsigned char)wait_time;
}

bk_err_t hooch_iic_write_byte(uint8_t dev_addr, uint8_t reg_addr, uint8_t data)
{
    if (!s_iic_initialized) {
        return BK_FAIL;
    }

    hooch_iic_start();
    hooch_iic_send_byte((dev_addr << 1) & 0xFE);  // 地址左移1位，写标志位=0
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    hooch_iic_send_byte(reg_addr);
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    hooch_iic_send_byte(data);
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    hooch_iic_stop();
    return BK_OK;
}

bk_err_t hooch_iic_read_byte(uint8_t dev_addr, uint8_t reg_addr, uint8_t *data)
{
    if (!s_iic_initialized || data == NULL) {
        return BK_FAIL;
    }

    hooch_iic_start();
    hooch_iic_send_byte((dev_addr << 1) & 0xFE);  // 地址左移1位，写标志位=0
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    hooch_iic_send_byte(reg_addr);
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    /* 重新发送起始信号 */
    hooch_iic_start();
    hooch_iic_send_byte((dev_addr << 1) | 0x01);  // 地址左移1位，读标志位=1
    if (hooch_iic_wait_ack(100) == 0) {
        hooch_iic_stop();
        return BK_FAIL;
    }

    /* 读取数据，发送NACK */
    *data = hooch_iic_recv_byte(0);
    hooch_iic_stop();

    return BK_OK;
}

/**
 * @brief 扫描I2C总线上的设备
 */
int hooch_iic_scan(uint8_t *found_addrs, int max_count)
{
    int count = 0;
    uint8_t addr;

    os_printf("[IIC] Scanning I2C bus...\r\n");

    for (addr = 1; addr < 128 && count < max_count; addr++) {
        hooch_iic_start();
        hooch_iic_send_byte((addr << 1) & 0xFE);  // 写地址
        if (hooch_iic_wait_ack(100) != 0) {  // !=0 表示收到ACK
            found_addrs[count++] = addr;
            os_printf("[IIC] Found device at 0x%02X (0x%02X write)\r\n", addr, (addr << 1) & 0xFE);
        }
        hooch_iic_stop();
        rtos_delay_milliseconds(5);  // 延时避免总线冲突
    }

    os_printf("[IIC] Scan complete, found %d devices\r\n", count);
    return count;
}
