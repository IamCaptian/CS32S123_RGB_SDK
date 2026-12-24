#include "include.h"

#define TRACE_EN                1

#if TRACE_EN
#define TRACE(...)              printf(__VA_ARGS__)
#else
#define TRACE(...)
#endif


static tft_cb_t tft_cb;

#if TFT_RGB_DOUBLE_BUFFER_TEST
#if defined(UI_BUF_JPG_DEER_26_JPG) && VIDEO_PLAY_EN
#define RGB_DB_FRAME_PREFIX_U16 32U
#else
#define RGB_DB_FRAME_PREFIX_U16 0U
#endif
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
// 800x480: 2 帧双缓冲, 第二帧复用 disp_buf(768KB), 避免 3 帧超出 PSRAM 2MB 可用区
extern u8 disp_buf[];
#define RGB_DB_FRAME_CNT 2U
#else
#if HOME_OVERLAY_DRAW_EN
// 1024x600 overlay 增量模式: 2 帧翻页 + rgb_db_frame[1] 复用为大量辅助画布(静态背景)
#define RGB_DB_FRAME_CNT 2U
#else
#define RGB_DB_FRAME_CNT 3U
#endif
// 每帧按 32 个 u16(64B) 向上取整, 保证第二帧像素起始地址也 64B 对齐 (1023x600 宽度下必须)
#define RGB_DB_FRAME_U16 \
    (((GUI_SCREEN_WIDTH * GUI_SCREEN_HEIGHT + RGB_DB_FRAME_PREFIX_U16) + 31U) & ~31U)
static u16 rgb_db_frame[2][RGB_DB_FRAME_U16]
    AT(.psram_buf.rgb_back) ALIGNED(64);
#endif

typedef enum {
    RGB_DB_OFF,
    RGB_DB_IDLE,
    RGB_DB_REQUEST,
    RGB_DB_DRAWING,
    RGB_DB_DRAWN,
} rgb_db_state_t;

extern void gpu_share_tft_init(bool rgbw_support, bool ramless_support,
                               void *ramless_buf, u16 ramless_line_wid);

static volatile rgb_db_state_t rgb_db_state;
static u32 rgb_db_frames[RGB_DB_FRAME_CNT];
static u32 rgb_db_front;
static volatile u32 rgb_db_scanning_next;
static volatile u32 rgb_db_ready;
static u32 rgb_db_render;
static volatile u32 rgb_db_display_frames;    // 实际显示出来的帧计数(每次翻页+1)

// 单帧绘制耗时统计(ms): 从发起绘制到 tft_frame_end 完成
static volatile u32 rgb_db_draw_t0_ms;
static u32 rgb_db_draw_last_ms;
static u32 rgb_db_draw_sum_ms;
static u32 rgb_db_draw_max_ms;
static u32 rgb_db_draw_cnt;
static u32 rgb_db_draw_report_ms;
// 分段统计: gui_refresh 耗时 / GPU 渲染耗时(frame_start->frame_end) / 排队等待
static volatile u32 rgb_db_refresh_ms;
static volatile u32 rgb_db_render_t0_ms;
static volatile u32 rgb_db_render_ms;
static u32 rgb_db_refresh_sum_ms;
static u32 rgb_db_render_sum_ms;
static u32 rgb_db_queue_sum_ms;

u32 tft_rgb_display_frame_cnt(void)
{
    return rgb_db_display_frames;
}

typedef enum {
    RGB_OVERLAY_IDLE,
    RGB_OVERLAY_QUEUED,
    RGB_OVERLAY_DRAWING,
    RGB_OVERLAY_DONE,
} rgb_overlay_state_t;

static volatile rgb_overlay_state_t rgb_overlay_state;
static volatile u32 rgb_frame_start_cnt;
static volatile u32 rgb_frame_end_cnt;
static u32 rgb_overlay_last_ms;

#if defined(UI_BUF_JPG_DEER_26_JPG) && VIDEO_PLAY_EN
static bool rgb_video_mode;

bool tft_rgb_video_is_active(void)
{
    return rgb_video_mode;
}
static u32 rgb_video_latched;

u32 tft_rgb_video_latched(void)
{
    return rgb_video_latched;
}

void tft_rgb_video_mode(bool enabled)
{
    if (enabled && !rgb_video_mode) {
        rgb_video_latched = 0;
    }
    rgb_video_mode = enabled;
}

void *tft_rgb_video_acquire(void)
{
    if (!rgb_video_mode || rgb_db_state != RGB_DB_IDLE || !(LCDCON & BIT(16))) {
        return NULL;
    }

    // Read ready first: the ISR can move it to scanning_next between these reads.
    u32 ready = rgb_db_ready;
    u32 pending = rgb_db_scanning_next;
    u32 scanning = LCDADR;
    for (u32 i = 0; i < RGB_DB_FRAME_CNT; i++) {
        u32 frame = rgb_db_frames[i];
        if (frame != rgb_db_front && frame != pending && frame != ready && frame != scanning) {
            return (void *)frame;
        }
    }
    return NULL;
}

bool tft_rgb_video_publish(void *frame)
{
    if (!rgb_video_mode || rgb_db_state != RGB_DB_IDLE || rgb_db_ready ||
        !(LCDCON & BIT(16))) {
        return false;
    }

    rgb_db_ready = (u32)frame;
    return true;
}
#endif

// PA14 receives the LCD VSYNC from PA5. TMR1 uses XOSC / 2.
// 帧周期 16.7ms(60Hz)，在帧结束前约 0.825 帧处开始轮询 LCDPEND 的翻转标志。
#define RGB_VSYNC_DELAY_US 13750U
#define RGB_VSYNC_POLL_US 40U
#define RGB_VSYNC_POLL_COUNT 88U
#define RGB_VSYNC_CAPTURE_US 150U
#define RGB_VSYNC_TMR_MODE (BIT(7) | BIT(4) | BIT(2))
#define RGB_VSYNC_TMR_TICKS_PER_US (XOSC_CLK_HZ / 2000000U)

#if (GUI_SELECT != GUI_LCD_800_480_OTP)
static bool rgb_vsync_enabled;
static u16 rgb_vsync_polls_left;
#endif

AT(.com_text.tft_spi)
static void tft_rgb_commit_frame(u32 pending)
{
    u32 address = rgb_db_ready;
    if (pending != BIT(31) || !address || rgb_db_scanning_next ||
        rgb_db_state == RGB_DB_OFF || !(LCDCON & BIT(16))) {
        return;
    }

    LCDADR = address;
    rgb_db_scanning_next = address;
    rgb_db_ready = 0;
}

AT(.com_text.tft_spi) __attribute__((noinline))
static void tft_rgb_commit_from_thread(void)
{
    GLOBAL_INT_DISABLE();
    tft_rgb_commit_frame(LCDPEND);
    GLOBAL_INT_RESTORE();
}

AT(.com_text.tft_spi) __attribute__((noinline))
static void tft_rgb_publish_drawn(void)
{
    GLOBAL_INT_DISABLE();
    rgb_db_ready = rgb_db_render;
    GLOBAL_INT_RESTORE();
}

#if (GUI_SELECT != GUI_LCD_800_480_OTP)
AT(.com_text.tft_spi)
static u32 tft_rgb_capture_rollover(void)
{
    TMR1CON = 0;
    TMR1CNT = 0;
    TMR1PR = 0xffffU;
    TMR1CON = (RGB_VSYNC_TMR_MODE & ~BIT(7)) | BIT(0);

    u32 pending = 0;
    for (unsigned int sample = 0; sample < 12000U; sample++) {
        pending = LCDPEND;
        if (pending == BIT(31) ||
            TMR1CNT >= RGB_VSYNC_TMR_TICKS_PER_US * RGB_VSYNC_CAPTURE_US) {
            break;
        }
    }
    return pending;
}

AT(.com_text.tft_spi)
static void tft_rgb_timer_isr(void)
{
    if (!(TMR1CON & BIT(9))) {
        return;
    }
    TMR1CPND = BIT(9);
    u32 pending = LCDPEND;
    u32 line = (pending >> 16) & 0x1ffU;
    bool near_rollover = pending == BIT(30) ||
                         (!(pending & (BIT(30) | BIT(31))) &&
                          line >= GUI_SCREEN_HEIGHT - 3U && line < GUI_SCREEN_HEIGHT);
    if (near_rollover || pending == BIT(31)) {
        if (near_rollover) {
            pending = tft_rgb_capture_rollover();
        }
        tft_rgb_commit_frame(pending);
        TMR1CON = 0;
    } else if (--rgb_vsync_polls_left == 0) {
        TMR1CON = 0;
    } else if (rgb_vsync_polls_left == RGB_VSYNC_POLL_COUNT - 1U) {
        TMR1CON = 0;
        TMR1CNT = 0;
        TMR1PR = RGB_VSYNC_TMR_TICKS_PER_US * RGB_VSYNC_POLL_US - 1U;
        TMR1CON = RGB_VSYNC_TMR_MODE | BIT(0);
    }
}

AT(.com_text.tft_spi)
static void tft_rgb_vsync_isr(void)
{
    const u32 irq_pending = BIT(16 + PORT_INT1_VECTOR);
    if (!(WKUPEDG & irq_pending)) {
        return;
    }
    WKUPCPND = irq_pending;
    TMR1CON = 0;
    TMR1CPND = BIT(9);
    TMR1CNT = 0;
    TMR1PR = RGB_VSYNC_TMR_TICKS_PER_US * RGB_VSYNC_DELAY_US - 1U;
    rgb_vsync_polls_left = RGB_VSYNC_POLL_COUNT;
    TMR1CON = RGB_VSYNC_TMR_MODE | BIT(0);
}
#endif

static void tft_rgb_vsync_start(void)
{
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
    // 800x480 OTP 屏没有 VSYNC 检测脚，翻页改由 TICK1 中断处理
    return;
#else
    if (TMR1CON & BIT(0)) {
        return;
    }
    CLKGAT0 |= BIT(1);
    sys_irq_init(IRQ_TMR1_VECTOR, 0, tft_rgb_timer_isr);
    port_gpio_set_in(IO_PA14, GPIOxPU200K);
    WKUPCPND = BIT(16 + PORT_INT1_VECTOR);
    port_irq_register(PORT_INT1_VECTOR, tft_rgb_vsync_isr);
    rgb_vsync_enabled = port_wakeup_init(IO_PA14, 1, 1);
    if (!rgb_vsync_enabled) {
        port_irq_free(PORT_INT1_VECTOR);
        PICEN &= ~BIT(IRQ_TMR1_VECTOR);
    }
#endif
}

static void tft_rgb_vsync_stop(void)
{
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
    return;
#else
    if (rgb_vsync_enabled) {
        port_irq_free(PORT_INT1_VECTOR);
        port_wakeup_exit(IO_PA14);
        PICEN &= ~BIT(IRQ_TMR1_VECTOR);
        TMR1CON = 0;
        TMR1CPND = BIT(9);
        rgb_vsync_enabled = false;
    }
#endif
}

static bool tft_rgb_in_flip_window(bool allow_short_wait)
{
    const u32 rollover_pending = BIT(31);
    u32 pending = LCDPEND;
    // 1023x600 的行计数超过 9bit, 必须取 10bit(0..1023); 4 寸 480 行同样兼容
    u32 phase = (pending >> 16) & 0x3ffU;
    bool near_last_line = !(pending & (BIT(30) | BIT(31))) &&
                          phase >= GUI_SCREEN_HEIGHT - 32U && phase < GUI_SCREEN_HEIGHT;
    if (allow_short_wait && (near_last_line || pending == BIT(30))) {
        // Keep looking through bit 30 alone. Only the validated rollover permits a write.
        u32 start = tick_get();
        do {
            pending = LCDPEND;
            if (pending == rollover_pending) {
                return true;
            }
        } while (tick_get() - start < 2U);
    }
    return pending == rollover_pending;
}

static void tft_rgb_double_buffer_start(void)
{
    lcd_drv_t *drv = lcd_drv_get_reg();
    rgb_db_frames[0] = DMA_ADR(drv->param.rgb_drv_param.refersh_dma_buf) | BIT(28);
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
    rgb_db_frames[1] = DMA_ADR(disp_buf) | BIT(28);
#elif HOME_OVERLAY_DRAW_EN
    rgb_db_frames[1] = DMA_ADR(&rgb_db_frame[0][RGB_DB_FRAME_PREFIX_U16]) | BIT(28);
#else
    rgb_db_frames[1] = DMA_ADR(&rgb_db_frame[0][RGB_DB_FRAME_PREFIX_U16]) | BIT(28);
    rgb_db_frames[2] = DMA_ADR(&rgb_db_frame[1][RGB_DB_FRAME_PREFIX_U16]) | BIT(28);
#endif
    rgb_db_front = rgb_db_frames[0];
    rgb_db_scanning_next = 0;
    rgb_db_ready = 0;
    rgb_db_state = RGB_DB_IDLE;
    rgb_db_draw_report_ms = tick_get();
}


static void tft_rgb_draw_stat_report(void)
{
    u32 now = tick_get();
    if (rgb_db_draw_report_ms == 0) {
        rgb_db_draw_report_ms = now;
        return;
    }
    if ((u32)(now - rgb_db_draw_report_ms) < 1000U) {
        return;
    }
    rgb_db_draw_report_ms = now;

    u32 cnt = rgb_db_draw_cnt;
    if (cnt) {
        u32 avg_x10 = rgb_db_draw_sum_ms * 10U / cnt;
        printf("[DRAW] frames=%u last=%ums avg=%u.%01ums max=%ums render=%ums queue=%ums refresh=%ums\n",
               cnt, rgb_db_draw_last_ms, avg_x10 / 10U, avg_x10 % 10U,
               rgb_db_draw_max_ms,
               rgb_db_render_sum_ms / cnt, rgb_db_queue_sum_ms / cnt,
               rgb_db_refresh_sum_ms / cnt);
    }
    rgb_db_draw_cnt = 0;
    rgb_db_draw_sum_ms = 0;
    rgb_db_draw_max_ms = 0;
    rgb_db_render_sum_ms = 0;
    rgb_db_queue_sum_ms = 0;
    rgb_db_refresh_sum_ms = 0;
}

static void tft_rgb_start_next_draw(void)
{
#if GUI_USE_SCREENSHOOT
    if (gui_get_screenshot()) {
        return;
    }
#endif
    // The ISR moves ready to scanning_next, so read the two in this order.
    u32 ready = rgb_db_ready;
    u32 scanning_next = rgb_db_scanning_next;
    for (unsigned int i = 0; i < RGB_DB_FRAME_CNT; i++) {
        u32 address = rgb_db_frames[i];
        if (address == rgb_db_front || address == scanning_next || address == ready) {
            continue;
        }

        rgb_db_render = address;
        gpu_share_tft_init(false, true, (void *)address, GUI_SCREEN_WIDTH);
        rgb_db_draw_t0_ms = tick_get();
        gui_refresh();
        rgb_db_refresh_ms = tick_get() - rgb_db_draw_t0_ms;
        rgb_db_state = RGB_DB_REQUEST;
        os_gui_draw_force();
        break;
    }
}

// Wait for this queued draw, even when the GUI worker has not started it yet.
bool tft_rgb_render_gui_to(void *buf)
{
    if (rgb_db_state != RGB_DB_IDLE || rgb_overlay_state != RGB_OVERLAY_IDLE) {
        printf("[HOME_AVI] overlay render busy db=%d ov=%d\n",
               (int)rgb_db_state, (int)rgb_overlay_state);
        return false;
    }

    gpu_share_tft_init(false, true, buf, GUI_SCREEN_WIDTH);
    gui_refresh();
    rgb_overlay_state = RGB_OVERLAY_QUEUED;
    u32 start = tick_get();
    os_gui_draw_force();

    while (rgb_overlay_state != RGB_OVERLAY_DONE && tick_get() - start < 1000U) {
        os_task_sleep(1);
    }

    rgb_overlay_last_ms = tick_get() - start;
    bool completed = rgb_overlay_state == RGB_OVERLAY_DONE;
    rgb_overlay_state = RGB_OVERLAY_IDLE;
    if (!completed) {
        printf("[HOME_AVI] overlay GPU draw callback timeout state=%d ms=%u fs=%u fe=%u in_frame=%d con=%08x\n",
               (int)rgb_overlay_state, rgb_overlay_last_ms,
               rgb_frame_start_cnt, rgb_frame_end_cnt,
               (int)tft_cb.flag_in_frame, DECON);
    } else if (rgb_overlay_last_ms >= 80U) {
        printf("[HOME_AVI] overlay GPU draw slow %ums\n", rgb_overlay_last_ms);
    }
    return completed;
}

static void tft_rgb_try_submit(bool allow_short_wait)
{
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
    // 800x480 OTP 屏没有 VSYNC 中断，翻页/补帧统一由 TICK1 中断完成
    (void)allow_short_wait;
    return;
#endif
#if defined(UI_BUF_JPG_DEER_26_JPG) && VIDEO_PLAY_EN && !HOME_OVERLAY_DRAW_EN
    // AVI publishes only from the PA14-triggered TMR1 interrupt.
    if (rgb_video_mode) {
        return;
    }
#endif
    if (!rgb_db_ready || rgb_db_scanning_next ||
        !tft_rgb_in_flip_window(allow_short_wait)) {
        return;
    }

    tft_rgb_commit_from_thread();
}

void tft_rgb_submit_before_gui(void)
{
    if (rgb_db_state != RGB_DB_OFF && (LCDCON & BIT(16))) {
        tft_rgb_try_submit(false);
    }
}

void tft_rgb_double_buffer_poll(void)
{
    if (rgb_db_state == RGB_DB_OFF || !(LCDCON & BIT(16))) {
        return;
    }

    tft_rgb_draw_stat_report();

    u32 scanning_next = rgb_db_scanning_next;
    if (scanning_next && LCDADR == scanning_next) {
        rgb_db_front = scanning_next;
        rgb_db_scanning_next = 0;
        rgb_db_display_frames++;
#if defined(UI_BUF_JPG_DEER_26_JPG) && VIDEO_PLAY_EN
        if (rgb_video_mode) {
            rgb_video_latched++;
        }
#endif
    }

    if (rgb_db_state == RGB_DB_DRAWN) {
        u32 draw_ms = tick_get() - rgb_db_draw_t0_ms;
        u32 render_ms = rgb_db_render_ms;
        u32 refresh_ms = rgb_db_refresh_ms;
        u32 queue_ms = draw_ms > render_ms + refresh_ms ? draw_ms - render_ms - refresh_ms : 0U;
        rgb_db_draw_last_ms = draw_ms;
        rgb_db_draw_sum_ms += draw_ms;
        rgb_db_render_sum_ms += render_ms;
        rgb_db_refresh_sum_ms += refresh_ms;
        rgb_db_queue_sum_ms += queue_ms;
        if (draw_ms > rgb_db_draw_max_ms) {
            rgb_db_draw_max_ms = draw_ms;
        }
        rgb_db_draw_cnt++;
        // Keep the most recent complete frame while the LCD waits for a flip.
        tft_rgb_publish_drawn();
        rgb_db_state = RGB_DB_IDLE;
    }

    tft_rgb_try_submit(true);

#if defined(UI_BUF_JPG_DEER_26_JPG) && VIDEO_PLAY_EN
    if (rgb_video_mode) {
        return;
    }
#endif
    if (rgb_db_state == RGB_DB_IDLE && (rgb_db_scanning_next || LCDADR == rgb_db_front)) {
        tft_rgb_start_next_draw();
    }
}

#if (GUI_SELECT == GUI_LCD_800_480_OTP)
// TICK1 中断(16.67ms)里调用：如果有画好的帧就翻页(改 LCDADR)，然后 kick 一帧
AT(.com_text.tft_spi)
static void tft_rgb_db_kick_flip(void)
{
    if (rgb_db_state == RGB_DB_OFF || !(LCDCON & BIT(19)) || !(LCDCON & BIT(16))) {
        return;
    }
    u32 address = rgb_db_ready;
    if (address && !rgb_db_scanning_next) {
        LCDADR = address;
        rgb_db_scanning_next = address;
        rgb_db_ready = 0;
    }
    LCDCON |= BIT(1);
}
#endif
#if HOME_OVERLAY_DRAW_EN && (GUI_SELECT != GUI_LCD_800_480_OTP)
void *tft_rgb_aux_frame(void)
{
    return (void *)((u32)&rgb_db_frame[1][RGB_DB_FRAME_PREFIX_U16] | BIT(28));
}

void *tft_rgb_video_frame(u32 idx)
{
    if (idx >= RGB_DB_FRAME_CNT) {
        return NULL;
    }
    return (void *)rgb_db_frames[idx];
}
#endif
#endif

tft_cb_t* tft_get_tft_cb(void)
{
    return &tft_cb;
}

AT(.com_text.tft_spi)
static void tft_te_refresh(void)
{
    TICK0CNT = 0;
    compo_cb.rtc_cnt = RTCCNT;
    compo_cb.rtc_cnt2 = RTCCON2;
    compo_cb.rtc_update = true;
#if TFT_RGB_DOUBLE_BUFFER_TEST
#if (GUI_SELECT == GUI_LCD_800_480_OTP)
    // 双缓冲: 每 16.67ms 翻页并 kick 一帧
    tft_rgb_db_kick_flip();
#endif
#else
#if GUI_USE_SCREENSHOOT
    if (!gui_get_screenshot())
#endif
    {
        os_gui_draw();
    }
#endif
}

AT(.com_text.tft_spi)
void tft_bglight_en(void)
{
    LCD_BL_EN();            //LCD BL(开背光)
}

AT(.com_text.tft_spi)
void tft_te_isr(void)
{
#if (PORT_TFT_INT != IO_NONE)
    if (WKUPEDG & BIT(16+PORT_TFT_INT_VECTOR)) {
        WKUPCPND = BIT(16+PORT_TFT_INT_VECTOR);

        bool flag_mode_nochange = true;
        if (tft_cb.te_mode != tft_cb.te_mode_next) {
            tft_cb.te_mode = tft_cb.te_mode_next;
            tft_cb.despi_baud = (tft_cb.te_mode > 0) ? tft_cb.despi_baud1 : tft_cb.despi_baud2;
            if (tft_cb.flag_in_frame) {
                tft_cb.tft_set_baud_kick = true;
            } else {
                LCDSPIBAUD = tft_cb.despi_baud;
            }
            flag_mode_nochange = false;
        }
        if (tft_cb.te_mode == 1) {
            //1TE MODE
            TICK1CNT = 0;
            TICK1CON |= BIT(0);         //TICK EN
        } else {
            //>1TE MODE, 如果Mode change停一个TE
            if (flag_mode_nochange) {
                tft_te_refresh();
            }
        }
        //延时打开背光
        if (tft_cb.te_bglight_cnt > 0) {
            tft_cb.te_bglight_cnt--;
            if (tft_cb.te_bglight_cnt == 0) {
                tft_cb.tft_bglight_first_set = true;
            }
        }
    }
#endif
}

AT(.com_text.tft_spi)
void tick_te_isr(void)
{
    if (TICK1CON & BIT(9)) {
        TICK1CON &= ~BIT(0);
        TICK1CPND = BIT(9);
        tft_te_refresh();
#if (PORT_TFT_INT == IO_NONE)
        TICK1CON |= BIT(0);
        //延时打开背光
        if (tft_cb.te_bglight_cnt > 0) {
            tft_cb.te_bglight_cnt--;
            if (tft_cb.te_bglight_cnt == 0) {
                tft_cb.tft_bglight_first_set = true;
            }
        }
#endif
    }
}

//将TE量化到0~100, 由于TE中断不及时，可能偶尔会超过100
AT(.com_text.tft_spi)
int tft_te_getnorm(void)
{
#if (PORT_TFT_INT == IO_NONE)
    return 0;
#else
    return TICK0CNT * 100 * 64 / (int)((XOSC_CLK_HZ / 1000) * TFT_TE_CYCLE);
#endif
}

//设置1TE / 2TE的波特率
void tft_set_baud(u8 baud1, u8 baud2)
{
    tft_cb.despi_baud1 = baud1;
    tft_cb.despi_baud2 = baud2;
    tft_cb.despi_baud = tft_cb.te_mode ? tft_cb.despi_baud1 : tft_cb.despi_baud2;
}

AT(.com_text.tft_spi)
void tft_frame_start(void)
{
    if (LCDCON == 0) {
        return;
    }

    tft_cb.flag_in_frame = true;
#if TFT_RGB_DOUBLE_BUFFER_TEST
    rgb_frame_start_cnt++;
    if (rgb_overlay_state == RGB_OVERLAY_QUEUED) {
        rgb_overlay_state = RGB_OVERLAY_DRAWING;
    }
    if (rgb_db_state == RGB_DB_REQUEST) {
        rgb_db_render_t0_ms = tick_get();
        rgb_db_state = RGB_DB_DRAWING;
    }
#endif
    tft_write_data_start();
}

AT(.com_text.tft_spi)
void tft_frame_end(void)
{
    if (LCDCON == 0) {
        return;
    }

    tft_write_end();
    tft_cb.flag_in_frame = false;
    if (tft_cb.tft_bglight_kick) {
        tft_cb.tft_bglight_kick = false;
        tft_cb.te_bglight_cnt = 3; //3TE后打开背光
    }
    if (tft_cb.tft_set_baud_kick) {
        tft_cb.tft_set_baud_kick = false;
        LCDSPIBAUD = tft_cb.despi_baud;
    }
#if TFT_RGB_DOUBLE_BUFFER_TEST
    rgb_frame_end_cnt++;
    if (rgb_overlay_state == RGB_OVERLAY_DRAWING) {
        rgb_overlay_state = RGB_OVERLAY_DONE;
    }
    if (rgb_db_state == RGB_DB_DRAWING) {
        rgb_db_render_ms = tick_get() - rgb_db_render_t0_ms;
        rgb_db_state = RGB_DB_DRAWN;
    }
#endif
}

//背光亮度初始设置检测
void tft_bglight_frist_set_check(void)
{
    if(!tft_cb.tft_bglight_first_set) {
        return ;
    }
    tft_cb.tft_bglight_first_set = false;

    tft_cb.tft_bglight_last_duty = 0;
    //todo:后续根据客户定制调整
    if(0 == tft_cb.tft_bglight_duty)
    {
        tft_cb.tft_bglight_duty = GUI_DEFAULT_BK;
        sys_cb.light_level = 5;
    }
    lcd_drv_set_brightness(tft_cb.tft_bglight_duty);
}

//设置TE MODE
void tft_set_temode(u8 mode)
{
    tft_cb.te_mode_next = mode;
}


void tft_init(void)
{

#if (PORT_TFT_INT != IO_NONE)
    CLKGAT0 |= BIT(30);                                 //TICK0
    delay_us(1);                                        //set CLKGAT0需要时间生效
    TICK0CON = BIT(6) | BIT(5) | BIT(2);                //div64[6:4], xosc26m[3:1]
    TICK0PR = 0xFFFF;
    TICK0CNT = 0;
    TICK0CON |= BIT(0);                                 //TICK EN

    CLKGAT0 |= BIT(31);                                 //TICK1
    TICK1CON = BIT(7) | BIT(6) | BIT(5) | BIT(2);       //TIE, div64[6:4], xosc26m[3:1]
    TICK1PR = (int)((XOSC_CLK_HZ / 1000) * TFT_TE_CYCLE_DELAY) / 64;
    TICK1CNT = 0;
    sys_irq_init(IRQ_TE_TICK_VECTOR, 0, tick_te_isr);

    tft_cb.te_mode = 0;                                 //初始化
    tft_cb.te_mode_next = 0;
    tft_set_temode(DEFAULT_TE_MODE);
#else
    CLKGAT0 |= BIT(31);                                 //TICK1
    TICK1CON = BIT(7) | BIT(6) | BIT(5) | BIT(2);       //TIE, div64[6:4], xosc26m[3:1]
    TICK1PR = (int)((XOSC_CLK_HZ / 1000) * TFT_TE_CYCLE) / 64;
    TICK1CNT = 0;
    TICK1CON |= BIT(0);
    sys_irq_init(IRQ_TE_TICK_VECTOR, 0, tick_te_isr);
#endif

#if (GUI_SELECT == GUI_TFT_320_ST77916)
    lcd_drv_register(&lcd_320_st77916_drv);
#elif (GUI_SELECT == GUI_OLED_466_ICNA3310B)
    lcd_drv_register(&lcd_oled_466_icna3310b_drv);
#elif (GUI_SELECT == GUI_OLED_368_ST7801N)
    lcd_drv_register(&lcd_oled_368_st7801n_drv);
#elif (GUI_SELECT == GUI_TFT_240_ST789_i80)
    lcd_drv_register(&lcd_240_st7789V3_i80_drv);
#elif (GUI_SELECT == GUI_LCD_480_ST7283)
    lcd_drv_register(&lcd_480_st7283_drv);
#elif (GUI_SELECT == GUI_LCD_480_ST7701S)
    lcd_drv_register(&lcd_480_st7701s_drv);
#elif (GUI_SELECT == GUI_LCD_800_ST7265)
    lcd_drv_register(&lcd_800_st7265_drv);
#elif (GUI_SELECT == GUI_LCD_1024_600_OTP)
    lcd_drv_register(&lcd_1024_600_otp_drv);
#elif (GUI_SELECT == GUI_LCD_800_480_OTP)
    lcd_drv_register(&lcd_800_480_otp_drv);
#elif (GUI_SELECT == GUI_TFT_360_JD9855)
    lcd_drv_register(&lcd_360_jd9855_drv);
#elif (GUI_SELECT == GUI_VGS_640)
    lcd_drv_register(&lcd_vga012a_drv);
#endif

    LCDSPIBAUD = 30;      //读ID建议在20M以内
    TRACE("TFT ID: %x\n", lcd_drv_read_id());
    LCDSPIBAUD = tft_cb.despi_baud;
    lcd_drv_init();
    lcd_drv_set_window(0, 0, GUI_SCREEN_WIDTH - 1, GUI_SCREEN_HEIGHT - 1);
    tft_cb.tft_bglight_kick = true; //延时打开背光
#if TFT_RGB_DOUBLE_BUFFER_TEST
    tft_rgb_double_buffer_start();
    tft_rgb_vsync_start();
#endif
}

void tft_exit(void)
{
#if TFT_RGB_DOUBLE_BUFFER_TEST
    tft_rgb_vsync_stop();
    TICK1CON = 0;
    rgb_db_state = RGB_DB_OFF;
    os_gui_draw_w4_done();
#endif
    if(!vddio_sleep_level) {
//        bsp_pwm_disable(PORT_TFT_BL); //关背光
        lcd_drv_set_brightness(0);
//    printf("%s:%d\n",__func__,__LINE__);
    }

    lcd_drv_deregister();

    TICK0CON = 0;
    TICK1CON = 0;
}
