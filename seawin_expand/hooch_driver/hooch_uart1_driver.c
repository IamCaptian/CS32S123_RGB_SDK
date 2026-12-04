#include "include.h"
#include "hooch_uart1_driver.h"

/*
 * UART1 (高速串口 HSUT0): TX=PB1, RX=PB0
 * 9600 8N1
 * 发送: huart_tx() DMA 方式(发送缓冲必须是 RAM, 且发送完成前不能释放)
 * 接收: rx_isr 中断回调 + 环形缓冲, 上层轮询 user_uart1_read()
 */

#define UART1_TX_BUF_SIZE   128
#define UART1_RX_DMA_SIZE   64
#define UART1_RING_SIZE     256
#define UART1_BAUD          9600

static u8 s_uart1_tx_buf[UART1_TX_BUF_SIZE];
static u8 s_uart1_rx_dma[UART1_RX_DMA_SIZE] ALIGNED(4);
static u8 s_uart1_ring[UART1_RING_SIZE];
static volatile u16 s_uart1_head;
static volatile u16 s_uart1_tail;
static volatile bool s_uart1_tx_done;

/* 驱动在回调返回后会重用 DMA 缓冲区, 必须当场把数据拷走 */
AT(.com_text.hooch_uart1)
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

AT(.com_text.hooch_uart1)
static void user_uart1_tx_isr(void)
{
    s_uart1_tx_done = true;
}

void user_uart1_init(void)
{
    huart_t huart;

    memset(&huart, 0, sizeof(huart));
    huart.tx_map    = HSUTTXMAP_G6_PB1;         //高速串口 TX = PB1
    huart.rx_map    = HSUTRXMAP_G5_PB0;         //高速串口 RX = PB0
    huart.baud      = UART1_BAUD;
    huart.rxbuf     = s_uart1_rx_dma;
    huart.rxbuf_len = sizeof(s_uart1_rx_dma);
    huart.tx_isr    = user_uart1_tx_isr;
    huart.rx_isr    = user_uart1_rx_isr;

    s_uart1_head    = 0;
    s_uart1_tail    = 0;
    s_uart1_tx_done = false;

    //必须连调两次. 这版SDK的huart_init第一次调用不会把RX完整使能,
    //第二次才补齐; 库会打印 "warn: huart_init cover", 属预期, 可忽略.
    huart_init(&huart);
    huart_init(&huart);
}

void user_uart1_transmit(unsigned char *buf, int len)
{
    if (buf == NULL || len <= 0) {
        return;
    }
    if (len > (int)sizeof(s_uart1_tx_buf)) {
        len = sizeof(s_uart1_tx_buf);
    }
    memcpy(s_uart1_tx_buf, buf, len);
    s_uart1_tx_done = false;
    huart_tx(s_uart1_tx_buf, (uint)len);
}

/* 从环形缓冲读取收到的字节, 返回实际读到的字节数 */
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
