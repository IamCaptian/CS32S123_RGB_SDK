#ifndef _HOOCH_UART1_DRIVER_H_
#define _HOOCH_UART1_DRIVER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化高速串口 HSUT0 (TX=PB1, RX=PB0, 9600, 8N1)
 */
void user_uart1_init(void);

/**
 * @brief UART1 发送接口
 * @param buf 数据缓冲
 * @param len 字节数
 */
void user_uart1_transmit(unsigned char *buf, int len);

/**
 * @brief 读取接口, 从高速串口接收 FIFO 读取数据
 * @param buf 存放读取数据的缓冲
 * @param len 期望读取的字节数
 * @return 实际读取到的字节数
 */
int user_uart1_read(unsigned char *buf, int len);

#ifdef __cplusplus
}
#endif

#endif
