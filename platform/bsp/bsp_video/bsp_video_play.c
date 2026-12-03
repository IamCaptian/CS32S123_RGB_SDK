#include "include.h"
#include "api_gpdma.h"
#include "api_jpeg.h"
#include "rt_thread.h"


#if VIDEO_PLAY_EN

#if CHIP_PACKAGE_SUPPORT_PSRAM
#   if ((GUI_SCREEN_WIDTH < IMAGE_SENSOR_WIDTH) || (GUI_SCREEN_HEIGHT < IMAGE_SENSOR_HEIGHT))
#       define VIDEO_PLAY_DISP_WID_MAX     IMAGE_SENSOR_WIDTH
#       define VIDEO_PLAY_DISP_HEI_MAX     IMAGE_SENSOR_HEIGHT
#   else
#       define VIDEO_PLAY_DISP_WID_MAX     GUI_SCREEN_WIDTH
#       define VIDEO_PLAY_DISP_HEI_MAX     GUI_SCREEN_HEIGHT
#   endif
#else
#   define VIDEO_PLAY_DISP_WID_MAX     240
#   define VIDEO_PLAY_DISP_HEI_MAX     320
#endif // CHIP_PACKAGE_SUPPORT_PSRAM
static FIL* video_play_fp;

#define AUDIO_BUFF_MAX          0x2000
#define LSEEK_MAP_BUFF_MAX      1024
#define AVI_FRAME_LEN           0x10000
#define AVI_JPEG_FIFO_LEN       0x1f000

static u8 avi_pcm_buff[AUDIO_BUFF_MAX] AT(.video_play.buf);
static u8 avi_lseek_buff[LSEEK_MAP_BUFF_MAX] AT(.video_play.buf);
static video_play_t video_play_cb AT(.video_play.buf);

#if PSRAM_SIZE
static u8 avi_frame_psram_buff[AVI_FRAME_LEN] AT(.psram_video_play.buf);
#else
static u8 avi_frame_buff[AVI_FRAME_LEN] AT(.video_play_buf.buf);
#endif

#if PSRAM_SIZE
static u8 video_play_disp_buff[VIDEO_PLAY_DISP_WID_MAX * VIDEO_PLAY_DISP_HEI_MAX * 2 + 8] AT(.psram_video_play_disp.buf);
#endif // PSRAM_SIZE

static u8 avi_jpeg_fifo_buff[AVI_JPEG_FIFO_LEN] AT(.avi_play_fifo.buff);    //AT(.psram_video_play_disp.buf);//放spram解码会慢一些, 需要psram_switch_cache转换一下
static bool avi_is_init;

#if TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
#include "functions/user_ui/func_user_home.h"

#define DEER_FRAME(index) {UI_BUF_JPG_DEER_##index##_JPG, UI_LEN_JPG_DEER_##index##_JPG}
static const struct {
    u32 address;
    u32 length;
} home_deer_frames[] = {
    DEER_FRAME(01),
    DEER_FRAME(02),
    DEER_FRAME(03),
    DEER_FRAME(04),
    DEER_FRAME(05),
    DEER_FRAME(06),
    DEER_FRAME(07),
    DEER_FRAME(08),
    DEER_FRAME(09),
    DEER_FRAME(10),
    DEER_FRAME(11),
    DEER_FRAME(12),
    DEER_FRAME(13),
    DEER_FRAME(14),
    DEER_FRAME(15),
    DEER_FRAME(16),
    DEER_FRAME(17),
    DEER_FRAME(18),
    DEER_FRAME(19),
    DEER_FRAME(20),
    DEER_FRAME(21),
    DEER_FRAME(22),
    DEER_FRAME(23),
    DEER_FRAME(24),
    DEER_FRAME(25),
    DEER_FRAME(26),
};
#undef DEER_FRAME

#define DEER_THREAD_STACK   2048U
#define DEER_THREAD_PRIO    25

static struct os_thread deer_thread;
static struct os_semaphore deer_request;
static u8 deer_thread_stack[DEER_THREAD_STACK] ALIGNED(16);
static bool deer_thread_started;
static bool deer_enabled;
static volatile bsp_deer_status_t deer_status;
static u8 *deer_target;
static s16 deer_page_offset;
static u32 deer_frame_index;
static volatile u32 deer_frame_timing;

#define DEER_RGB565_ROW_BYTES   (GUI_SCREEN_WIDTH * 2U)
/* The JPEG library processes pairs of 16-row MCUs for this 4:2:0 stream. */
#define DEER_JPEG_MCU_BYTES     (16U * DEER_RGB565_ROW_BYTES)
#define DEER_JPEG_STRIP_BYTES   (4U * DEER_JPEG_MCU_BYTES)
#define DEER_JPEG_HEADER_BYTES  8U
#define DEER_JPEG_PIXEL_OFFSET  64U
#define DEER_DMA_COPY_BYTES     (8U * DEER_RGB565_ROW_BYTES)

static u8 deer_jpeg_input[0xa000] ALIGNED(64);
static u8 deer_jpeg_strip[DEER_JPEG_PIXEL_OFFSET + DEER_JPEG_STRIP_BYTES] ALIGNED(64);

static void deer_copy_strip(u8 *dst, u8 *src, u32 length)
{
    while (length) {
        u32 bytes = length < DEER_DMA_COPY_BYTES ? length : DEER_DMA_COPY_BYTES;
        // DMA uses the noncached PSRAM alias. Pixels are never CPU-written.
        gpdma1_memcpy((void *)((u32)dst & ~BIT(28)), src, bytes);
        dst += bytes;
        src += bytes;
        length -= bytes;
    }
}

static bool deer_decode_error(const char *stage, int result)
{
    printf("[HOME_AVI] %s failed: %d\n", stage, result);
    return false;
}

static bool deer_decode_frame(u8 *frame, s16 page_offset, u32 length)
{
    u8 *pixels = deer_jpeg_strip + DEER_JPEG_PIXEL_OFFSET;
    u8 *header = pixels - DEER_JPEG_HEADER_BYTES;
    u32 start = tick_get();
    u32 overlay_ms = 0;
    int first = jpeg_decode(header, DEER_JPEG_STRIP_BYTES + DEER_JPEG_HEADER_BYTES,
                            deer_jpeg_input, length);
    if (first <= (int)DEER_JPEG_HEADER_BYTES) {
        return deer_decode_error("jpeg first strip", first);
    }
    if (GET_LE32(header) != 0x24150U ||
        GET_LE16(header + 4) != GUI_SCREEN_WIDTH ||
        GET_LE16(header + 6) != GUI_SCREEN_HEIGHT) {
        return deer_decode_error("jpeg header", first);
    }

    const u32 total = DEER_RGB565_ROW_BYTES * GUI_SCREEN_HEIGHT;
    int decoded = first - DEER_JPEG_HEADER_BYTES;
    for (u32 offset = 0; ; ) {
        if (decoded <= 0 || (u32)decoded > DEER_JPEG_STRIP_BYTES ||
            (u32)decoded > total - offset || (u32)decoded % DEER_JPEG_MCU_BYTES) {
            return deer_decode_error("jpeg strip length", decoded);
        }
        u32 overlay_start = tick_get();
        func_user_home_avi_blend((u16 *)pixels, offset / DEER_RGB565_ROW_BYTES,
                                 (u32)decoded / DEER_RGB565_ROW_BYTES, page_offset);
        overlay_ms += tick_get() - overlay_start;
        deer_copy_strip(frame + offset, pixels, (u32)decoded);
        offset += (u32)decoded;
        if (offset == total) {
            break;
        }
        decoded = jpeg_decode_continue(pixels, DEER_JPEG_STRIP_BYTES);
    }
    deer_frame_timing = ((tick_get() - start) << 16) | (overlay_ms & 0xffffU);
    return true;
}

static void deer_worker(void *arg)
{
    (void)arg;
    const u32 frame_count = sizeof(home_deer_frames) / sizeof(home_deer_frames[0]);
    for (;;) {
        if (os_sem_take(&deer_request, OS_WAITING_FOREVER) != OS_EOK) {
            continue;
        }

        u32 length = home_deer_frames[deer_frame_index].length;
        bool ok = false;
        if (length <= sizeof(deer_jpeg_input)) {
            os_mutex_gui_take();
            os_spiflash_read(deer_jpeg_input, home_deer_frames[deer_frame_index].address, length);
            ok = deer_decode_frame(deer_target, deer_page_offset, length);
            os_mutex_gui_release();
        } else {
            deer_decode_error("JPEG resource size", length);
        }
        if (++deer_frame_index == frame_count) {
            deer_frame_index = 0;
        }
        deer_status = ok ? BSP_DEER_READY : BSP_DEER_FAILED;
    }
}

bool bsp_video_deer_start(void)
{
    if (deer_enabled || avi_is_init) {
        return false;
    }
    if (!deer_thread_started) {
        if (os_sem_init(&deer_request, "deer", 0, OS_IPC_FLAG_FIFO) != OS_EOK) {
            return false;
        }
        if (os_thread_init(&deer_thread, "deer", deer_worker, NULL, deer_thread_stack,
                           sizeof(deer_thread_stack), DEER_THREAD_PRIO, 10) != OS_EOK) {
            os_sem_detach(&deer_request);
            return false;
        }
        if (os_thread_startup(&deer_thread) != OS_EOK) {
            os_thread_detach(&deer_thread);
            os_sem_detach(&deer_request);
            return false;
        }
        deer_thread_started = true;
    }

    bsp_jpgdec_init(1);
    sys_clk_req(INDEX_VIDEO, VIDEO_CLK_SEL);
    deer_frame_index = 0;
    deer_frame_timing = 0;
    deer_status = BSP_DEER_IDLE;
    deer_enabled = true;
    return true;
}

void bsp_video_deer_stop(void)
{
    if (!deer_enabled) {
        return;
    }
    // Wait for the worker before releasing the decoder and frame.
    while (deer_status == BSP_DEER_BUSY) {
        os_task_sleep(1);
    }
    bsp_jpgdec_exit();
    sys_clk_free(INDEX_VIDEO);
    deer_status = BSP_DEER_IDLE;
    deer_enabled = false;
}

bool bsp_video_deer_request(void *frame, s16 page_offset)
{
    if (!deer_enabled || frame == NULL || deer_status == BSP_DEER_BUSY) {
        return false;
    }

    deer_target = frame;
    deer_page_offset = page_offset;
    deer_status = BSP_DEER_BUSY;
    if (os_sem_release(&deer_request) != OS_EOK) {
        deer_status = BSP_DEER_FAILED;
        return false;
    }
    return true;
}

bsp_deer_status_t bsp_video_deer_status(void)
{
    return deer_status;
}

u32 bsp_video_deer_frame_timing(void)
{
    return deer_frame_timing;
}

u8 *bsp_video_deer_overlay(void)
{
    return (u8 *)psram_switch_cache(video_play_disp_buff);
}
#endif


/*
 *如果启用加密，底层回调这个函数获取KEY
 */
u32 video_play_key_get(void)
{
    return 7852;
}

/*
 * 以下函数供库调用
 */
u8 avi_file_read(u8 *buf, u32 btr)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        UINT br;
        return fs_read (video_play_fp, buf, btr, &br);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        if ((u32)buf >= 0x20000000) {
            u8 *rbuf = ab_malloc(btr);
            os_spiflash_read(rbuf, video_play_cb.res_addr + video_play_cb.seek_ofs, btr);
            memcpy(buf, rbuf, btr);
            ab_free(rbuf);
        } else {
            os_spiflash_read(buf, video_play_cb.res_addr + video_play_cb.seek_ofs, btr);
        }

        video_play_cb.seek_ofs += btr;
        return 0;
    }
    return 0;
}
u8 avi_file_write(u8* buf, u32 btw)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        UINT bw;
        return fs_write (video_play_fp, buf, btw, &bw);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        return 0;
    }
    return 0;
}

u8 avi_file_lseek(u32 ofs)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        return fs_lseek (video_play_fp, ofs);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        video_play_cb.seek_ofs = ofs;
        return 0;
    }
    return 0;

}
u32 avi_file_tell(void)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        return fs_tell(video_play_fp);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        return video_play_cb.seek_ofs;
    }
    return 0;
}

u8 avi_file_close(void)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        return fs_close(video_play_fp);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        video_play_cb.seek_ofs = 0;
        return 0;
    }
    return 0;
}

u8 avi_file_creat_fastmap(void* buff, u32 len)
{
    if (video_play_cb.type == VIDEO_PLAY_FATFS) {
        return fs_creat_fastmap(video_play_fp, buff, len);
    } else if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        return 0;
    }
    return 0;
}


void *avi_malloc(u32 size)
{
    return ab_malloc(size);
}

void avi_free(void *ptr)
{

    //printf("free:%x %x\n", ptr, __builtin_return_address(0));
    ab_free(ptr);
}

void *avi_realloc(void *ptr, u32 new_size)
{
    return ab_realloc(ptr, new_size);
}

#if PSRAM_SIZE
//有PSRAM时放到PSRAM, 否则360*360*2(253KB)会把SRAM的bss撑爆(超过camera heap起始地址)
u8 disp_buf[VIDEO_PLAY_DISP_WID_MAX*VIDEO_PLAY_DISP_HEI_MAX*2] AT(.psram_buf.disp);
#else
u8 disp_buf[VIDEO_PLAY_DISP_WID_MAX*VIDEO_PLAY_DISP_HEI_MAX*2];
#endif

/**
 * video play init
 */
void bsp_video_play_init(u32 res_addr)
{

    if (avi_is_init) {
        return;
    }

    u16 wid = VIDEO_PLAY_DISP_WID_MAX;
    u16 hei = VIDEO_PLAY_DISP_HEI_MAX;

    memset(&video_play_cb, 0, sizeof(video_play_t));
    memset(avi_pcm_buff, 0, sizeof(avi_pcm_buff));
    memset(avi_lseek_buff, 0, sizeof(avi_lseek_buff));
    video_play_cb.avi_pcm_buff      = avi_pcm_buff;
    video_play_cb.avi_pcm_buff_size = AUDIO_BUFF_MAX;
    video_play_cb.lseek_buff        = avi_lseek_buff;
    video_play_cb.lseek_buff_size   = LSEEK_MAP_BUFF_MAX;
#if PSRAM_SIZE
    memset(avi_frame_psram_buff, 0, sizeof(avi_frame_psram_buff));
    video_play_cb.avi_frame_buff     = (u8*)psram_switch_cache(avi_frame_psram_buff);
    video_play_cb.avi_frame_buff_size= sizeof(avi_frame_psram_buff);
#else
    memset(avi_frame_buff, 0, sizeof(avi_frame_buff));
    video_play_cb.avi_frame_buff     = avi_frame_buff;
    video_play_cb.avi_frame_buff_size= AVI_FRAME_LEN;
#endif

    if (DVP_DISP_WIDTH && DVP_DISP_HIGHT) {
#if PSRAM_SIZE == 0
//        void customer_heap_init(void);
//        customer_heap_init();
        video_play_cb.disp_buff = disp_buf;//ab_malloc(wid*hei*2 + 8);
#else
        memset(psram_switch_cache(video_play_disp_buff), 0, sizeof(video_play_disp_buff));
        video_play_cb.disp_buff = (u8*)psram_switch_cache(video_play_disp_buff);
#endif // PSRAM_SIZE

        printf("video play disp<%d>(%d*%d):%dKB <%x>\n", PSRAM_SIZE, wid, hei, (wid*hei*2 + 8)/1024, video_play_cb.disp_buff);

        if (video_play_cb.disp_buff == NULL) {
            printf("bsp_video_play_init disp_buff ERR\n");
            halt(HALT_MALLOC);
        }
        video_play_cb.disp_buff_size     = wid*hei*2 + 8;
        video_play_cb.disp_width         = wid;
        video_play_cb.disp_height        = hei;
        if (res_addr != 0) {
            video_play_cb.type = VIDEO_PLAY_FLASH;
            video_play_cb.res_addr = res_addr;
        } else {
            video_play_cb.type = VIDEO_PLAY_FATFS;
        }
    }

    video_play_cb.avi_jpeg_fifo_buff = avi_jpeg_fifo_buff;
    video_play_cb.avi_jpeg_fifo_buff_size = AVI_JPEG_FIFO_LEN;
    bsp_jpgdec_init(1);
    sys_clk_req(INDEX_VIDEO, VIDEO_CLK_SEL);
    avi_is_init = true;

    //蓝牙音乐正在播放
    if (bsp_bt_disp_status() <= BT_STA_CONNECTED) {
        bsp_sys_mute();
    }
}


/**
 * video play uninit
 */
void bsp_video_play_uninit(void)
{
    if (avi_is_init == false) {
        return;
    }

    bsp_video_stop();
    bsp_jpgdec_exit();

    if(video_play_cb.disp_buff != NULL){
        printf("disp_buff:%x\n", video_play_cb.disp_buff);
    	os_gui_draw_w4_done();
//        ab_free(disp_buff);
    }

#if PSRAM_SIZE == 0
    if(video_play_cb.disp_buff != NULL){
//        ab_free(video_play_cb.disp_buff);
        void customer_heap_init(void);
        customer_heap_init();
    }
#endif // PSRAM_SIZE

    video_play_cb.avi_pcm_buff   = NULL;
    video_play_cb.lseek_buff     = NULL;
    video_play_cb.avi_frame_buff = NULL;
    video_play_cb.disp_buff      = NULL;

    sys_clk_free(INDEX_VIDEO);
    avi_is_init = false;
    printf("bsp_video_play_uninit\n");
}

//bool bsp_video_is_init(void)
//{
//    return avi_is_init;
//}

void avi_play_start_callback(bool audio_exit)
{
    if (audio_exit && !sbc_is_bypass() /*&& bsp_bt_disp_status() > BT_STA_CONNECTED*/) {
        printf("-->bypass\n");
        bt_audio_bypass();
        bsp_sys_mute();
    }
}

/**
 * bsp video play
 */
void *bsp_video_play(FIL* fp)
{
    if (sys_cb.mp3_res_playing) {
        music_control(MUSIC_MSG_STOP);
        while(mp3_res_process()) {          //wait mp3 stop
            WDT_CLR();
            vusb4s_reset_clr_cnt();
        }
    }

    video_play_fp = fp;
    u8 *show_buff = api_video_play_start(fp, &video_play_cb);

    if(show_buff != NULL){
        u32 ticks = tick_get();
        do {
            if (tick_check_expire(ticks, 500)) {
                printf("bsp_video_play<0x%x>:%d*%d\n", GET_LE32(&show_buff[0]), GET_LE16(&show_buff[4]), GET_LE16(&show_buff[6]));
                printf("show err\n");
                return NULL;
            }
            func_process();
        } while (GET_LE32(&show_buff[0]) != 0x24150 || GET_LE16(&show_buff[4]) == 0 || GET_LE16(&show_buff[6]) == 0);
//        printf("bsp_video_play<0x%x>:%d*%d\n", GET_LE32(&show_buff[0]), GET_LE16(&show_buff[4]), GET_LE16(&show_buff[6]));
        if (avi_audio_exsit_get()) {
            bsp_sys_unmute();
        }
    }

    if((u32)show_buff >= 0x30000000){
        dcache_writeback_region ((void*)show_buff, 8);
    }


    return (void*)show_buff;
}


/**
 * bsp video play stop
 */
void bsp_video_stop(void)
{

    if (video_play_cb.type == VIDEO_PLAY_FLASH) {
        avi_file_close();
    }

    api_video_play_stop();


//    bt_audio_enable();
}


/*
 *avi播放过程中，播放资源区的音频,打断视频播放
 */
void bsp_video_mp3_res_play(u32 addr, u32 len)
{
    AVISTA  sta;

    if (len == 0 || sys_cb.mp3_res_playing) {
        return;
    }
    sta = api_video_play_sta_get();
    if(sta == AVI_STA_PLAYING){
        os_gui_draw_w4_done();
        api_video_play_set_pp(1);
        delay_5ms(20);
    }

	mp3_res_play(addr, len);

    if(sta == AVI_STA_PLAYING){
        while(mp3_res_process()) {
            WDT_CLR();
            vusb4s_reset_clr_cnt();
        }
        api_video_play_set_pp(0);
    }
}

#endif // VIDEO_PLAY_EN

