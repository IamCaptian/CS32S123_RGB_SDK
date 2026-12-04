/**
 * @file example_huart.c
 * @brief CS32S123 HUART DMA 收发回环例程。
 * @note 用跳线连接 PB1(TX) 和 PB0(RX)，波特率为 115200。
 */

#include "include.h"
#include "example.h"
#include "huart.h"

#include <string.h>

#define HUART_TEST_BAUD          1500000
#define HUART_TEST_TIMEOUT_MS    100

static u8 huart_test_data[] __attribute__((aligned(4))) = {0x55, 0xaa, 0x00, 0xff, 0x12, 0x34, 0x56, 0x78};
static u8 huart_rx_dma[64] __attribute__((aligned(4)));
static u8 huart_test_rx[sizeof(huart_test_data)];
static volatile u8 huart_test_rx_count;
static volatile bool huart_test_tx_done;

AT(.com_text.example_huart)
static void example_huart_rx_isr(u8 *data, u32 len)
{
    /* 驱动会在回调返回后重用 DMA 缓冲区。 */
    for (u32 i = 0; i < len && huart_test_rx_count < sizeof(huart_test_rx); i++) {
        huart_test_rx[huart_test_rx_count++] = data[i];
    }
}

AT(.com_text.example_huart)
static void example_huart_tx_isr(void)
{
    huart_test_tx_done = true;
}

/** @brief 校验 HUART 的 DMA 发送完成回调和回环接收数据。 */
void example_huart_dma(void)
{
#if HUART_DUMP_EN
    if (xcfg_cb.huart_dump_en) {
        printf("[huart] disable HUART debug before running the example\n");
        return;
    }
#endif

    huart_t config = {
        .tx_map = HSUTTXMAP_G6_PB1,
        .rx_map = HSUTRXMAP_G5_PB0,
        .baud = HUART_TEST_BAUD,
        .rxbuf = huart_rx_dma,
        .rxbuf_len = sizeof(huart_rx_dma),
        .tx_isr = example_huart_tx_isr,
        .rx_isr = example_huart_rx_isr,
    };

    huart_test_rx_count = 0;
    huart_test_tx_done = false;
    Err_Huart result = huart_init(&config);
    if (result != ERR_HUART_SUCCESS) {
        printf("[huart] init failed: %d\n", result);
        return;
    }

    result = huart_dma_tx(huart_test_data, sizeof(huart_test_data));
    if (result != ERR_HUART_SUCCESS) {
        printf("[huart] DMA TX failed: %d\n", result);
        huart_exit();
        return;
    }

    u32 start = tick_get();
    while ((!huart_test_tx_done || huart_test_rx_count < sizeof(huart_test_rx)) &&
           !tick_check_expire(start, HUART_TEST_TIMEOUT_MS)) {
        delay_5ms(1);
    }

    huart_exit();
    u8 count = huart_test_rx_count;
    bool passed = huart_test_tx_done && count == sizeof(huart_test_rx) &&
                  memcmp(huart_test_rx, huart_test_data, sizeof(huart_test_data)) == 0;
    printf("[huart] DMA TX done=%u RX=%u bytes %s\n", (unsigned)huart_test_tx_done,
           (unsigned)count, passed ? "PASS" : "FAIL");
}
