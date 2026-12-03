#ifndef __BSP_AVI_H__
#define __BSP_AVI_H__


/**
 * bsp avi play
 */
void *bsp_video_play(FIL* fp);

/**
 * bsp avi play stop
 */
void bsp_video_stop(void);

/**
 * avi播放过程中，播放资源区的音频
 */
void bsp_video_mp3_res_play(u32 addr, u32 len);

/**
 * avi播放初始化
 */
void bsp_video_play_init(u32 res_addr);

typedef enum {
    BSP_DEER_IDLE,
    BSP_DEER_BUSY,
    BSP_DEER_READY,
    BSP_DEER_FAILED,
} bsp_deer_status_t;

bool bsp_video_deer_start(void);
void bsp_video_deer_stop(void);
bool bsp_video_deer_request(void *frame, s16 page_offset);
bsp_deer_status_t bsp_video_deer_status(void);
/* Last completed frame: total ms in high half, overlay DMA and blend ms in low half. */
u32 bsp_video_deer_frame_timing(void);
u32 bsp_video_deer_frame_prep_overlap(void);
u32 bsp_video_deer_frame_de_overlap(void);
u32 bsp_video_deer_frame_phases(void);
u32 bsp_video_deer_frame_de_phases(void);
u32 bsp_video_deer_frame_io_phases(void);
u32 bsp_video_deer_frame_jpeg_overlap(void);
u32 bsp_video_deer_frame_total_io(void);

/**
 * video play uninit
 */
void bsp_video_play_uninit(void);

u8 *bsp_video_deer_overlay(void);

#endif
