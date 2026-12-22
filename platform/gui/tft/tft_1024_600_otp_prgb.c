#include "include.h"
// 中景园 7.0寸 1024x600 OTP RGB565 屏 (7003HK-D)
// 参考厂家 01-SWM34SVET6-RGB565例程:
//   HSW=20, HBP=140, HFP=160, VSW=3, VBP=20, VFP=12
// 面板初始化参数已由 OTP 固化, RGB 模式不需要 SPI 命令, 复位后直接送 RGB 数据。
// 注意: SDK 的 hback_porch / vback_porch 是"含 sync 宽度"的总值。
// 有效宽度按厂家测试配置取 1023 (GUI_SCREEN_WIDTH), 1024 宽时 GPU 绘制会异常复位。

#if (GUI_SELECT == GUI_LCD_1024_600_OTP)

#ifndef PORT_LCD_RST
#define PORT_LCD_RST                    IO_NONE
#endif

static u8 refersh_dma_buf[GUI_SCREEN_WIDTH*GUI_SCREEN_HEIGHT*GUI_COLOR_DEPTH] AT(.psram_buf.lcd);

static void tft_1024_600_otp_init(void)
{
#if (PORT_LCD_RST != IO_NONE)
    gpio_t gpio;

    gpio_cfg_init(&gpio, PORT_LCD_RST);
    gpio.sfr[GPIOxFEN] &= ~BIT(gpio.num);
    gpio.sfr[GPIOxDE]  |= BIT(gpio.num);
    gpio.sfr[GPIOxDIR] &= ~BIT(gpio.num);

    gpio.sfr[GPIOxSET] = BIT(gpio.num);
    delay_ms(20);
    gpio.sfr[GPIOxCLR] = BIT(gpio.num);
    delay_ms(20);
    gpio.sfr[GPIOxSET] = BIT(gpio.num);
    delay_ms(120);
#else
    delay_ms(120);
#endif
}

lcd_drv_t lcd_1024_600_otp_drv = {
    .io = {
        .rgb_drv_io = {
            .data = {
                .dio = {
                    .d0 = PORT_TFT_LCD_D0,
                    .d1 = PORT_TFT_LCD_D1,
                    .d2 = PORT_TFT_LCD_D2,
                    .d3 = PORT_TFT_LCD_D3,
                    .d4 = PORT_TFT_LCD_D4,
                    .d5 = PORT_TFT_LCD_D5,
                    .d6 = PORT_TFT_LCD_D6,
                    .d7 = PORT_TFT_LCD_D7,
                    .d8 = PORT_TFT_LCD_D8,
                    .d9 = PORT_TFT_LCD_D9,
                    .d10 = PORT_TFT_LCD_D10,
                    .d11 = PORT_TFT_LCD_D11,
                    .d12 = PORT_TFT_LCD_D12,
                    .d13 = PORT_TFT_LCD_D13,
                    .d14 = PORT_TFT_LCD_D14,
                    .d15 = PORT_TFT_LCD_D15,
                }
            },

            .control = {
                .cio = {
                    .display = PORT_LCD_DISPLAY,
                    .de = PORT_LCD_DE,
                    .clk = PORT_TFT_LCD_SCL,
                    .vsync = PORT_LCD_VSYNC,
                    .hsync = PORT_LCD_HSYNC,
                }
            },
        },
    },

    .io_type = LCD_IO_PRGB16,
    .param = {
        .rgb_drv_param = {
            .clk_select     = LCD_SELECT_XOSC_X2CLK,
#if (GUI_SCREEN_WIDTH == 480) && (GUI_SCREEN_HEIGHT == 480)
            // 480x480 测试时序: 48MHz / (1+1) = 24MHz。
            // 24MHz / ((480+3+200+200) * (480+2+10+108)) = 45.3Hz,
            // 与原 4 寸 SDK 时序一致, 降低 RGB 扫描占用的 PSRAM 带宽。
            .clk_div        = 1,
            .in_rgb         = LCD_IN_RGB565,
            .out_rgb        = LCD_OUT_RGB888,
            .vsync_width    = 2,
            .vfront_proch   = 108,
            .vback_porch    = 10,
            .hsync_width    = 3,
            .hfront_porch   = 200,
            .hback_porch    = 200,
#else
            // 48MHz / (0+1) = 48MHz。
            // 1344 x 635 x 56.2Hz = 48MHz, 与厂家 60Hz 时序基本一致。
            .clk_div        = 0,
            .in_rgb         = LCD_IN_RGB565,
            .out_rgb        = LCD_OUT_RGB888,
            .vsync_width    = 3,
            .vfront_proch   = 12,
            .vback_porch    = 20 + 3,           // VBP + VSW
            .hsync_width    = 20,
            .hfront_porch   = 160,
            .hback_porch    = 140 + 20,         // HBP + HSW
#endif
            .refersh_dma_buf = (lcd_color_t*)refersh_dma_buf,
            .refersh_dma_buf_size = GUI_SCREEN_WIDTH*GUI_SCREEN_HEIGHT*GUI_COLOR_DEPTH,
        },
    },

    .tft_reg_init = tft_1024_600_otp_init,
    .tft_set_window = NULL,
    .tft_read_id = NULL,
    .tft_set_brightness = NULL,
    .tft_te_isr = NULL,
};

#endif
