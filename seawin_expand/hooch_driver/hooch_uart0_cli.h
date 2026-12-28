#ifndef _HOOCH_UART0_CLI_H_
#define _HOOCH_UART0_CLI_H_

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 初始化日志口 UART0 双线收发(TX=PB3, RX=PB4)并启动 CLI 任务
 *        波特率与日志口一致(1500000)
 */
void hooch_uart0_cli_init(void);

#ifdef __cplusplus
}
#endif

#endif
