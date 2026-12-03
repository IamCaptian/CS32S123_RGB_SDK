#include "include.h"
#include "hooch_uart2_driver.h"

/*
 * UART2 (普通串口 UART1 外设): TX=PB8, RX=PB9
 * 9600 8N1
 * 接收方式: rx_isr 中断回调 + 环形缓冲
 */

#define UART2_RING_SIZE   256

static u8   s_uart2_ring[UART2_RING_SIZE];
static volatile u16 s_uart2_head = 0;
static volatile u16 s_uart2_tail = 0;

static void user_uart2_rx_isr(uint8_t *buf, uint32_t len)
{
    uint32_t i;

    if (buf == NULL) {
        return;
    }

    for (i = 0; i < len; i++) {
        u16 next = (u16)((s_uart2_head + 1) % UART2_RING_SIZE);
        if (next != s_uart2_tail) {
            s_uart2_ring[s_uart2_head] = buf[i];
            s_uart2_head = next;
        }
    }
}

void user_uart2_init(unsigned char mode)
{
    uart_t uart;

    memset(&uart, 0, sizeof(uart));
    uart.type   = UART_TYPE_1;
    uart.tx_map = UT1TXMAP_G2_PB8;
    uart.rx_map = UT1RXMAP_G2_PB9;
    uart.baud   = 9600;

    if (mode) {
        uart.rx_isr = user_uart2_rx_isr;
        s_uart2_head = 0;
        s_uart2_tail = 0;
    }

    uart_init(&uart);
}

void user_uart2_transmit(unsigned char *buf, int len)
{
    if (buf == NULL || len <= 0) {
        return;
    }

    uart_bufs_tx(UART_TYPE_1, buf, (u16)len);
}

/* 上层从环形缓冲读取收到的字节, 返回实际读到的字节数 */
int user_uart2_read(unsigned char *buf, int len)
{
    int cnt = 0;

    if (buf == NULL || len <= 0) {
        return 0;
    }

    while (cnt < len && s_uart2_tail != s_uart2_head) {
        buf[cnt++] = s_uart2_ring[s_uart2_tail];
        s_uart2_tail = (u16)((s_uart2_tail + 1) % UART2_RING_SIZE);
    }

    return cnt;
}

/* 当前 SDK 未提供 CLI 框架, 保留接口占位 */
void hooch_uart2_cli_register(void)
{
}
