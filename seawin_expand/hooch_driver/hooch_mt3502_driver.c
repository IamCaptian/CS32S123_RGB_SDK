

#include "hooch_mt3502_driver.h"
#include "gpio_driver.h"
#include "hooch_mt3502_iic_driver.h"
#include "hooch_buzzer_spi_driver.h"
#include <driver/gpio.h>
#include <driver/gpio_types.h>
#include "hooch_cpu0_cpu1_event.h"
#include "hooch_dev.h"
#if (CONFIG_SYS_CPU0)

#ifndef MT3502_TUNE_PERCENT
#define MT3502_TUNE_PERCENT 140U
#endif

#define MT3502_BEEP_THRESH_SLOW ((uint32_t)(2000U) * (uint32_t)(MT3502_TUNE_PERCENT) / 100U)
#define MT3502_BEEP_THRESH_MAX  ((uint32_t)(7000U) * (uint32_t)(MT3502_TUNE_PERCENT) / 100U)
#define MT3502_SPEED_DEADBAND   300U
#define MT3502_THRESH_GAIN      ((((uint32_t)(10U) * (uint32_t)(MT3502_TUNE_PERCENT)) + 99U) / 100U)

extern gpio_id_t hooch_boot_get_wakeup_gpio_id(void);

static beken_semaphore_t mt3502_sema = NULL;
static beken_mutex_t mt3502_reboot_gate_mutex = NULL;
static int mt3502_reboot_gate_open = 0;

gpio_config_t mt3502_int = {0};
/*光电编码器线程*/
static beken_thread_t user_mt3502_thread_handle = NULL;
/*光电编码器任务*/
static void user_mt3502_task(beken_thread_arg_t arg);
/*记录光电编码器数值*/
static int mt3502_step = 0;
/*光电编码器偏移量*/
static int mt3502_offset = 0;

static int mt3502_x_new = 0;
static int mt3502_x_dir = 0;
int mt3502_x_value = 0;
static uint32_t mt3502_beep_accum = 0;
static uint32_t mt3502_speed_ema = 0;
static int mt3502_last_dir = 0;
static void mt3502_int_gpio_isr(gpio_id_t id) {

  if (mt3502_sema) {
    os_printf("mt3502_int_gpio_isr\n");
    bk_gpio_disable_interrupt(GPIO_15);
    rtos_set_semaphore(&mt3502_sema);
  }
}
beken_mutex_t mt3502_value_mutex = NULL;

static int mt3502_reboot_is_enabled(void) {
  int enabled = 0;

  if (mt3502_reboot_gate_mutex &&
      rtos_lock_mutex_timeout(&mt3502_reboot_gate_mutex, BEKEN_NEVER_TIMEOUT) ==
          kNoErr) {
    enabled = mt3502_reboot_gate_open;
    rtos_unlock_mutex(&mt3502_reboot_gate_mutex);
  }

  return enabled;
}
/**
 * @brief MT3502光电传感器初始化
 * @param
 * @note CPU1中调用
 * @warning NULL
 */
void kk_mt3502_init(void) {
  if (user_mt3502_thread_handle != NULL) {
    return;
  }

  os_printf("kk_mt3502_init!!\r\n");
  int ret;

  ret = rtos_init_semaphore_ex(&mt3502_sema, 1, 0);
  if (kNoErr != ret) {
    mt3502_sema = NULL;
    os_printf("Error: rtos_init_semaphore_ex: %d\r\n", ret);
  }

  if (mt3502_value_mutex == NULL) {
    ret = rtos_init_mutex(&mt3502_value_mutex);
    if (ret != kNoErr) {
      os_printf("Error: mt3502_value_mutex: %d\r\n", ret);
    }
  }
  if (mt3502_reboot_gate_mutex == NULL) {
    ret = rtos_init_mutex(&mt3502_reboot_gate_mutex);
    if (ret != kNoErr) {
      os_printf("Error: mt3502_reboot_gate_mutex: %d\r\n", ret);
    }
  }

  ret = rtos_create_thread(
      &user_mt3502_thread_handle, 4, "user_mt3502_thread_handle",
      (beken_thread_function_t)user_mt3502_task, 2048, NULL);
  if (ret != kNoErr) {
    os_printf("Error: user_main_task_thread_cpu1: %d\r\n", ret);
  }
}

/**
 * @brief MT3502光电传感器检测任务
 * @param
 * @note 转一圈17000
 * @warning NULL
 */
static void user_mt3502_task(beken_thread_arg_t arg) {
  int ret;
  u8 data[10];
  int delta_x = 0;
  int delta_y = 0;
  unsigned int op_time = 0;
  user_i2c_init();
  gpio_id_t wakeup_gpio = hooch_boot_get_wakeup_gpio_id();
  if (!((wakeup_gpio == GPIO_12) || (wakeup_gpio == GPIO_15))) {
    os_printf("mt3503 init\n");
    MT3502_Reset();
    MT3502_Check_id();
    MT3502_Init();
  }else
  {
    os_printf("mt3502 not init\n");
  }
  // unsigned char test[10];
  // gpio_config_t user_gpio = {0};
  // gpio_dev_unmap(GPIO_15);
  // user_gpio.io_mode = GPIO_INPUT_ENABLE;
  // user_gpio.func_mode = GPIO_SECOND_FUNC_DISABLE;
  // user_gpio.pull_mode = GPIO_PULL_UP_EN;
  // BK_LOG_ON_ERR(bk_gpio_set_config(GPIO_15, &user_gpio));
  // BK_LOG_ON_ERR(bk_gpio_register_isr(GPIO_44, mt3502_int_gpio_isr));
  // BK_LOG_ON_ERR(bk_gpio_set_interrupt_type(GPIO_44,
  // GPIO_INT_TYPE_LOW_LEVEL)); bk_gpio_enable_interrupt(GPIO_44);
  while (1) {
    rtos_delay_milliseconds(10);
    mt3502_sensor_Read_Byte(MT3502_address, Delta_X_Lo, &data[1]);
    mt3502_sensor_Read_Byte(MT3502_address, Delta_XY_Hi, &data[3]);
    delta_x = ((u8)data[3] & 0xf0) >> 4;
    delta_x = (delta_x << 8) | data[1];
    if ((delta_x & 0x0800) == 0x0800) {
      delta_x = delta_x - 0x1000;
    }
    delta_x = -delta_x;

    if (delta_x != 0) {
      uint32_t ding_count = 0;
      uint32_t abs_delta_x = (uint32_t)((delta_x < 0) ? -delta_x : delta_x);
      int dir = (delta_x > 0) ? 1 : -1;
      if (mt3502_value_mutex &&
          rtos_lock_mutex_timeout(&mt3502_value_mutex, BEKEN_NEVER_TIMEOUT) ==
              kNoErr) {
        if (dir != mt3502_last_dir) {
          mt3502_last_dir = dir;
          mt3502_beep_accum = 0;
          mt3502_speed_ema = 0;
        }
        mt3502_x_dir = dir;
        mt3502_x_new += delta_x;
        mt3502_step += delta_x;
        mt3502_beep_accum += abs_delta_x;
        mt3502_speed_ema = (mt3502_speed_ema * 7U + abs_delta_x) / 8U;
        // while (mt3502_beep_accum >= 1200) {
        //   mt3502_beep_accum -= 1200;
        //   ding_count++;
        // }
        uint32_t threshold = MT3502_BEEP_THRESH_SLOW;
        if (mt3502_speed_ema > MT3502_SPEED_DEADBAND) {
          threshold += (mt3502_speed_ema - MT3502_SPEED_DEADBAND) * MT3502_THRESH_GAIN;
          if (threshold > MT3502_BEEP_THRESH_MAX) {
            threshold = MT3502_BEEP_THRESH_MAX;
          }
        }

        if (mt3502_beep_accum >= threshold) {
          ding_count++;
          mt3502_beep_accum = 0;
        }
        rtos_unlock_mutex(&mt3502_value_mutex);
      }
      while (ding_count > 0) {
        ding_count--;
        #if (CONFIG_SYS_CPU0)
        if (mt3502_reboot_is_enabled()) {
          bk_reboot();
        }else{

        hooch_dev_mt3502_callback(dir);
        }
        #endif
        /*蜂鸣*/

        // if (dir < 0) {

        //   os_printf("left\r\n");
        // } else {

        //   os_printf("righr\r\n");
        // }
      }
    }
  }
}

/**
 * @brief MT3502光电传感器读取
 * @param
 * @note NULL
 * @warning NULL
 */
void mt3502_sensor_Read_Byte(unsigned char addr, unsigned char reg,
                             unsigned char *data) {

  unsigned char i;
  user_i2c_start();
  user_i2c_write((addr << 1) + 0);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_addr_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }
  user_i2c_write(reg);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_reg_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }
  user_i2c_stop();
  rtos_delay_milliseconds(1);
  user_i2c_start();
  user_i2c_write((addr << 1) + 1);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_read_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }

  *data = user_i2c_read();
  user_i2c_ack(0);
  user_i2c_stop();
}
/**
 * @brief MT3502光电传感器写
 * @param
 * @note NULL
 * @warning NULL
 */
void mt3502_sensor_Wirte_Byte(unsigned char addr, unsigned char reg,
                              unsigned char data) {
  unsigned char i;
  user_i2c_start();
  user_i2c_write((addr << 1) + 0);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_addr_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }
  user_i2c_write(reg);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_reg_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }

  user_i2c_write(data);
  if (user_i2c_wait_ack(100) == 0) {
    // os_printf("mt3502_wait_wirte_ack fail\n\r\n");
    user_i2c_stop();
    return;
  }

  user_i2c_stop();
}
/**
 * @brief MT3502初始化
 * @param
 * @note NULL
 * @warning NULL
 */
    void MT3502_Init(void) {

  mt3502_sensor_Wirte_Byte(MT3502_address, 0x09, 0x5A);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7F, 0x5A);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x0D, 0x40);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x0E, 0x00);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x0B, 0x30);  // 睡眠模式下 192ms扫描一次  满足条件就进入休眠，无等待
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x0A, 0x00);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x0F, 0x10);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7E, 0x01);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x19, 0x0C);
  // mt3502_sensor_Wirte_Byte(MT3502_address,0x26,0x01);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7E, 0x02);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x57, 0x06); //?
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x28, 0x02);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x29, 0x00);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x2A, 0x00);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x2B, 0x20);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x1C, 0x44);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x1F, 0x4a);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x20, 0x10);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x21, 0x10);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x75, 0x90);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x76, 0x90);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x77, 0xA0);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x14, 0x10);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x1b, 0x72);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x52, 0x30);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x5C, 0x50);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7E, 0x02);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x67, 0x13);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x2E, 0x48);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x30, 0x2f);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x3F, 0x06);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x53, 0x06);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x34, 0x56);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x70, 0x40);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x71, 0xE8);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x72, 0xcf);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7E, 0x03);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x35, 0x03);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x30, 0x31);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x40, 0x65);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x7E, 0x01);
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x05, 0x18); // SLEEP1 SLEEP2
}

void MT3502_Reset(void) {
  mt3502_sensor_Wirte_Byte(MT3502_address, 0x06, 0x80);
  rtos_delay_milliseconds(10);
}

void MT3502_Check_id(void) {
  u8 data[10];
rtos_delay_milliseconds(10);
  mt3502_sensor_Read_Byte(MT3502_address, Product_ID1, &data[0]);
  os_printf("[MT3503] Product_ID1=0x%02x   \r\n", data[0]);
  mt3502_sensor_Read_Byte(MT3502_address, Product_ID2, &data[0]);
  os_printf("[MT3503] Product_ID2=0x%02x   \r\n", data[0]);
}

int get_mt3502_step(void) {
  int v = 0;
  if (mt3502_value_mutex &&
      rtos_lock_mutex_timeout(&mt3502_value_mutex, BEKEN_NEVER_TIMEOUT) ==
          kNoErr) {
    v = mt3502_step;
    rtos_unlock_mutex(&mt3502_value_mutex);
  }
  return v;
}

int get_mt3502_step_move(void) {
  int v = 0;
  if (mt3502_value_mutex &&
      rtos_lock_mutex_timeout(&mt3502_value_mutex, BEKEN_NEVER_TIMEOUT) ==
          kNoErr) {
    v = mt3502_x_new;
    mt3502_x_new = 0;
    rtos_unlock_mutex(&mt3502_value_mutex);
  }
  return v;
}

void hooch_mt3502_reboot_gate_unlock(void) {
  if (mt3502_reboot_gate_mutex &&
      rtos_lock_mutex_timeout(&mt3502_reboot_gate_mutex, BEKEN_NEVER_TIMEOUT) ==
          kNoErr) {
    mt3502_reboot_gate_open = 1;
    rtos_unlock_mutex(&mt3502_reboot_gate_mutex);
  }
}

void hooch_mt3502_reboot_gate_lock(void) {
  if (mt3502_reboot_gate_mutex &&
      rtos_lock_mutex_timeout(&mt3502_reboot_gate_mutex, BEKEN_NEVER_TIMEOUT) ==
          kNoErr) {
    mt3502_reboot_gate_open = 0;
    rtos_unlock_mutex(&mt3502_reboot_gate_mutex);
  }
}
#endif
