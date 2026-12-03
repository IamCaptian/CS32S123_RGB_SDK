#include "hooch_buzzer_spi_driver.h"

#define BUZZER_SPI_BIT_US       ((1000000 + BUZZER_SPI_FREQ - 1) / BUZZER_SPI_FREQ)
#define BUZZER_SPI_BYTE_US      (BUZZER_SPI_BIT_US * 8)
#define BUZZER_DING_BUF_SIZE    512

static bool s_buzzer_spi_inited = false;
static u8 s_ding_buf[BUZZER_DING_BUF_SIZE] __attribute__((aligned(4)));

/**
 * @brief 按频率/占空比生成一段方波数据
 * @return 生成的字节数
 */
static u32 buzzer_build_ding_wave(void)
{
    u32 period_us = 1000000 / BUZZER_DING_FREQ_HZ;
    u32 high_us = period_us * BUZZER_DING_DUTY / 100;
    u32 low_us = period_us - high_us;
    u32 high_bytes = (high_us + BUZZER_SPI_BYTE_US - 1) / BUZZER_SPI_BYTE_US;
    u32 low_bytes = (low_us + BUZZER_SPI_BYTE_US - 1) / BUZZER_SPI_BYTE_US;
    u32 total_bytes = (BUZZER_DING_TIME_US + BUZZER_SPI_BYTE_US - 1) / BUZZER_SPI_BYTE_US;
    u32 offset = 0;

    if (total_bytes > sizeof(s_ding_buf)) {
        total_bytes = sizeof(s_ding_buf);
    }
    if (high_bytes == 0) {
        high_bytes = 1;
    }
    if (low_bytes == 0) {
        low_bytes = 1;
    }

    while (offset < total_bytes) {
        for (u32 i = 0; i < high_bytes && offset < total_bytes; i++) {
            s_ding_buf[offset++] = 0xFF;
        }
        for (u32 i = 0; i < low_bytes && offset < total_bytes; i++) {
            s_ding_buf[offset++] = 0x00;
        }
    }

    return total_bytes;
}

/**
 * @brief 初始化蜂鸣器 SPI（DMA 发送）
 */
Err_Spi hooch_buzzer_spi_init(void)
{
    spi_t spi;
    Err_Spi ret;

    if (s_buzzer_spi_inited) {
        return ERR_SPI_SUCCESS;
    }

    memset(&spi, 0, sizeof(spi));
    spi.type = BUZZER_SPI_TYPE;
    spi.map = BUZZER_SPI_MAP;
    spi.cs = BUZZER_SPI_CS_IO;
    spi.clk_hz = BUZZER_SPI_FREQ;
    spi.bus = BUSMODE_1BIT_IN_1BIT_OUT;
    // clkids = 0, smps = 0，即 SPI 模式 0，空闲低电平、上升沿采样

    // SPI1 的时钟门 plugin_init 里没打开，这里手动打开（参照 bsp_spi1flash.c）
    CLKGAT0 |= BIT(13);
    delay_us(10);

    ret = spi_init(&spi);
    printf("[BUZZER_SPI] spi_init ret=%d\n", ret);
    if (ret != ERR_SPI_SUCCESS) {
        return ret;
    }

    // 有片选时才需要把 CS 配成输出，蜂鸣器一般不接 CS
    if (BUZZER_SPI_CS_IO != IO_NONE) {
        port_gpio_set_out(BUZZER_SPI_CS_IO, 1);
    }

    s_buzzer_spi_inited = true;
    printf("[BUZZER_SPI] init done, clk=%dHz\n", BUZZER_SPI_FREQ);

    return ERR_SPI_SUCCESS;
}

/**
 * @brief 用 SPI DMA 阻塞发送一段数据
 */
Err_Spi hooch_buzzer_spi_send(const u8 *buf, u32 len)
{
    Err_Spi ret;

    if (!s_buzzer_spi_inited) {
        return ERR_SPI_NO_INIT;
    }
    if (buf == NULL) {
        return ERR_SPI_BUF;
    }
    if (len == 0) {
        return ERR_SPI_LEN;
    }
    if (BUZZER_SPI_CS_IO != IO_NONE) {
        spi_cs_en(BUZZER_SPI_CS_IO);
    }
    ret = spi_dma_tx(BUZZER_SPI_TYPE, (u8 *)buf, len);
    if (ret == ERR_SPI_SUCCESS) {
        spi_wait(BUZZER_SPI_TYPE);   // 阻塞等待 DMA 发送完成
    }
    if (BUZZER_SPI_CS_IO != IO_NONE) {
        spi_cs_dis(BUZZER_SPI_CS_IO);
    }

    return ret;
}

/**
 * @brief 发送“哒”一声
 */
Err_Spi hooch_buzzer_spi_ding(void)
{
    u32 len = buzzer_build_ding_wave();

    return hooch_buzzer_spi_send(s_ding_buf, len);
}
