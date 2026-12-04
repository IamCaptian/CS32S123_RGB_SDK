#include "include.h"
#include "hooch_uart1_driver.h"

/*
 * UART1 (普通串口 UART0 外设): TX=PB0, RX=PB1
 * 9600 8N1
 * 接收方式: rx_isr 中断回调 + 环形缓冲
 */

#define UART1_RING_SIZE   256

static u8   s_uart1_ring[UART1_RING_SIZE];
static volatile u16 s_uart1_head = 0;
static volatile u16 s_uart1_tail = 0;

static void user_uart1_rx_isr(uint8_t *buf, uint32_t len)
{
    uint32_t i;

    if (buf == NULL) {
        return;
    }

    for (i = 0; i < len; i++) {
        u16 next = (u16)((s_uart1_head + 1) % UART1_RING_SIZE);
        if (next != s_uart1_tail) {
            s_uart1_ring[s_uart1_head] = buf[i];
            s_uart1_head = next;
        }
    }
}

void user_uart1_init(void)
{
    uart_t uart;

    memset(&uart, 0, sizeof(uart));
    uart.type   = UART_TYPE_0;
    uart.tx_map = UT0TXMAP_G3_PB0;
    uart.rx_map = UT0RXMAP_G3_PB1;
    uart.baud   = 9600;
    uart.rx_isr = user_uart1_rx_isr;

    s_uart1_head = 0;
    s_uart1_tail = 0;

    uart_init(&uart);
}

void user_uart1_transmit(unsigned char *buf, int len)
{
    if (buf == NULL || len <= 0) {
        return;
    }

    uart_bufs_tx(UART_TYPE_0, buf, (u16)len);
}

/* 上层从环形缓冲读取收到的字节, 返回实际读到的字节数 */
int user_uart1_read(unsigned char *buf, int len)
{
    int cnt = 0;

    if (buf == NULL || len <= 0) {
        return 0;
    }

    while (cnt < len && s_uart1_tail != s_uart1_head) {
        buf[cnt++] = s_uart1_ring[s_uart1_tail];
        s_uart1_tail = (u16)((s_uart1_tail + 1) % UART1_RING_SIZE);
    }

    return cnt;
} 
