#include "include.h"
// 中景园 7.0寸 800x480 OTP RGB565 屏
// 按屏规格书时序(60Hz):
//   DCLK 典型 33MHz
//   H: HSW+HBP=46 fixed (HSW=30, HBP=16), HFP=210, 有效 800, 总 1056
//   V: VSW+VBP=23 fixed (VSW=13, VBP=10), VFP=22,  有效 480, 总 525

#if (GUI_SELECT == GUI_LCD_800_480_OTP)

#ifndef PORT_LCD_RST
#define PORT_LCD_RST                    IO_NONE
#endif

static u8 refersh_dma_buf[GUI_SCREEN_WIDTH*GUI_SCREEN_HEIGHT*GUI_COLOR_DEPTH] AT(.psram_buf.lcd);

static void tft_800_480_otp_init(void)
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

lcd_drv_t lcd_800_480_otp_drv = {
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
            // PLL0_DIV2 = 589/2 = 294.5MHz, /(8+1) ≈ 32.72MHz (规格书 DCLK 典型 33MHz)
            .clk_select     = LCD_SELECT_PLL0_DIV2,
            .clk_div        = 8,
            .in_rgb         = LCD_IN_RGB565,
            .out_rgb        = LCD_OUT_RGB888,
            .vsync_width    = 13,               // VSW
            .vfront_proch   = 22,               // VFP: 480+13+10+22 = 525
            .vback_porch    = 10 + 13,          // VBP(10) + VSW(13) = 23 fixed
            .hsync_width    = 30,               // HSW
            .hfront_porch   = 210,              // HFP: 800+30+16+210 = 1056
            .hback_porch    = 16 + 30+ 50,          // HBP(16) + HSW(30) = 46 fixed
            .refersh_dma_buf = (lcd_color_t*)refersh_dma_buf,
            .refersh_dma_buf_size = GUI_SCREEN_WIDTH*GUI_SCREEN_HEIGHT*GUI_COLOR_DEPTH,
        },
    },

    .tft_reg_init = tft_800_480_otp_init,
    .tft_set_window = NULL,
    .tft_read_id = NULL,
    .tft_set_brightness = NULL,
    .tft_te_isr = NULL,
};

#endif
