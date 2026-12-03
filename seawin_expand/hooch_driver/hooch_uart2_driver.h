#ifndef _HOOCH_UART2_DRIVER_H_
#define _HOOCH_UART2_DRIVER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化 UART2 (TX=PB8, RX=PB9, 9600, 8N1)
 * @param mode 0=仅初始化串口  1=初始化串口+注册接收中断
 */
void user_uart2_init(unsigned char mode);

/**
 * @brief UART2 发送接口
 * @param buf 数据缓冲
 * @param len 字节数
 */
void user_uart2_transmit(unsigned char *buf, int len);

/**
 * @brief UART2 读取接口, 从接收环形缓冲读取数据
 * @param buf 存放读取数据的缓冲
 * @param len 期望读取的字节数
 * @return 实际读取到的字节数
 */
int user_uart2_read(unsigned char *buf, int len);

/**
 * @brief 注册 CLI 命令占位接口 (当前 SDK 无 CLI 框架)
 */
void hooch_uart2_cli_register(void);

#ifdef __cplusplus
}
#endif

#endif
