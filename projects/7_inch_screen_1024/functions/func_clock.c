#include "include.h"
#include "func.h"
#include "func_clock.h"
#include "user_ui/func_user_home.h"

#if TRACE_EN
#define TRACE(...)              printf(__VA_ARGS__)
#else
#define TRACE(...)
#endif

#define DIALPLATE_NUM               (sizeof(dialplate_info) / sizeof(u32))
#define DIALPLATE_BTF_IDX           DIALPLATE_NUM - 1        //蝴蝶表盘默认最后一个
#define DIALPLATE_CUBE_IDX          DIALPLATE_NUM - 2        //立方体表盘默认倒数第二个
#define DIALPLATE_WINDMILL_IDX      DIALPLATE_NUM - 3        //风车表盘默认倒数第三个
#define DIALPLATE_FISH_IDX          DIALPLATE_NUM - 4        //鱼表盘默认倒数第四个
#define DIALPLATE_HOURGLASS_IDX     DIALPLATE_NUM - 5        //沙漏表盘默认倒数第四个
#define DIALPLATE_COMPASS_IDX       DIALPLATE_NUM - 6        //指南针表盘默认倒数第六个
#define DIALPLATE_TIMEMAP_IDX       DIALPLATE_NUM - 8

//主页分页数量（与 func_user_home.c 保持一致）
#define HOME_PAGE_CNT               4

const u32 dialplate_info[] = {
    UI_BUF_DIALPLATE_1_BIN,
     UI_BUF_DIALPLATE_8_BIN,                //精准时图

#if AVI_DIALPLATE_EN && VIDEO_PLAY_EN
    UI_BUF_DIALPLATE_AVI_2_BIN,
#endif // AVI_DIALPLATE_EN

    UI_BUF_DIALPLATE_COMPASS_BIN,         //指南针
    UI_BUF_DIALPLATE_HOURGLASS_BIN,       //沙漏
    UI_BUF_DIALPLATE_FISH_BIN,            //鱼
    UI_BUF_DIALPLATE_WINDMILL_BIN,        //风车
    UI_BUF_DIALPLATE_CUBE_BIN,
    UI_BUF_DIALPLATE_BTF_BIN,

};

//表盘快捷按钮编号表
const u8 quick_btn_tbl[] =
{
    FUNC_NULL,
    FUNC_HEARTRATE,
    FUNC_BT,
    FUNC_ALARM_CLOCK,
    FUNC_BLOOD_OXYGEN,
    FUNC_BLOODSUGAR,
    FUNC_BLOOD_PRESSURE,
    FUNC_BREATHE,
    FUNC_CALCULATOR,

    FUNC_CAMERA,
    FUNC_TIMER,
    FUNC_SLEEP,
    FUNC_STOPWATCH,
    FUNC_WEATHER,
    FUNC_GAME,
    FUNC_STYLE,
    FUNC_ALTITUDE,
    FUNC_MAP,
    FUNC_MESSAGE,
    FUNC_SCAN,
    FUNC_VOICE,
    FUNC_COMPASS,
    FUNC_ADDRESS_BOOK,
    FUNC_SPORT,
    FUNC_CALL,
    FUNC_FINDPHONE,
    FUNC_CALENDAER,
    FUNC_ACTIVITY,
    FUNC_FLASHLIGHT,
    FUNC_SETTING,
};

bool func_clock_time_map_swithing(void);
int compo_get_animation_id(void);
void compo_animation_manual_next(compo_animation_t *animation);
void func_switch_to(u8 sta, u16 switch_mode);
compo_form_t *func_clock_cube_form_create(void);
compo_form_t *func_clock_butterfly_form_create(void);
compo_form_t *func_clock_windmill_form_create(void);
compo_form_t *func_clock_fish_form_create(void);
compo_form_t *func_clock_hourglass_form_create(void);
compo_form_t *func_clock_compass_form_create(void);
void func_clock_cube_message(size_msg_t msg);
void func_clock_butterfly_message(size_msg_t msg);
void func_clock_windmill_message(size_msg_t msg);
void func_clock_fish_message(size_msg_t msg);
void func_clock_hourglass_message(size_msg_t msg);
void func_clock_compass_message(size_msg_t msg);
void func_clock_cube_process(void);
void func_clock_butterfly_process(void);
void func_clock_windmill_process(void);
void func_clock_fish_process(void);
void func_clock_hourglass_process(void);
void func_clock_windmill_pbubbles_destory(void);
void func_clock_compass_process(void);
void func_clock_time_map_init(void);

u8 func_clock_compass_init();
u16 func_clock_preview_get_type(void);

u8 func_clock_get_max_dialplate_num(void)
{
    return (sizeof(dialplate_info) / sizeof(u32));
}

u32 func_clock_get_dialplate_info(u8 index)
{
    return dialplate_info[index];
}

u32 func_clock_get_dialplate_cube_idx(void)
{
    return DIALPLATE_CUBE_IDX;
}

u32 func_clock_get_dialplate_butterfly_idx(void)
{
    return DIALPLATE_BTF_IDX;
}

//创建主页窗体（原时钟表盘已被用户主页替代）
compo_form_t *func_clock_form_create(void)
{
    return func_user_home_form_create();
}

//子功能公共事件处理
void func_clock_sub_process(void)
{
    func_process();                                     //刷新UI
}

//子功能公共消息处理
void func_clock_sub_message(size_msg_t msg)
{
    func_message(msg);
}

//主页翻页控制块
static page_tp_move_t home_ptm;
static u8 home_page_idx;

//根据当前偏移刷新导航栏选中态
static void func_clock_page_update(void)
{
    s16 offset = compo_page_move_get_offset(&home_ptm);
    u8 idx = (u8)((-offset + GUI_SCREEN_WIDTH / 2) / GUI_SCREEN_WIDTH);

    if (idx >= HOME_PAGE_CNT) {
        idx = HOME_PAGE_CNT - 1;
    }
    if (idx != home_page_idx) {
        home_page_idx = idx;
        func_user_home_page_set(idx);
    }
}

#if VIDEO_PLAY_EN && TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
#define HOME_AVI_ENABLED 1
//此值用于启动日志。实际帧率由 LCD 刷新和后台帧是否就绪决定。
#define HOME_DEER_FPS    50U
//屏幕帧率调试打印开关: 0=关闭 [HOME_AVI]/[HOME_SYNC] 每秒统计打印
#define HOME_AVI_LOG_EN  0

static bool home_avi_active;
static bool home_avi_started;
static void *home_avi_target;
static u32 home_avi_fps_tick;
static u32 home_avi_fps_last;
static u32 home_avi_shown;
static u32 home_avi_last_shown_tick;
static u32 home_avi_max_gap;
static u32 home_avi_queued;
static u32 home_avi_queued_last;
static struct {
    u32 min_gap;
    u32 gap_over_37;
    u32 poll_batch;
} home_avi_sync;

static void home_avi_start(void)
{
    home_avi_active = true;
    home_avi_started = false;
    home_avi_queued = 0;
    home_avi_target = NULL;
    tft_rgb_video_mode(true);
    // Match the system clock used by the measured overlay path.
    sys_clk_set(SYS_192M);
}

static void home_avi_stop(void)
{
    if (!home_avi_active) {
        return;
    }

    bsp_video_deer_stop();
    func_user_home_avi_overlay_release();
    home_avi_active = false;
    home_avi_started = false;
    home_avi_target = NULL;
    tft_rgb_video_mode(false);
    sys_clk_free(INDEX_USER1);
}

static void home_avi_report(u32 now)
{
    u32 shown = tft_rgb_video_latched();
    if (shown != home_avi_shown) {
        if (home_avi_shown && shown - home_avi_shown == 1U) {
            u32 gap = now - home_avi_last_shown_tick;
            if (!home_avi_sync.min_gap || gap < home_avi_sync.min_gap) {
                home_avi_sync.min_gap = gap;
            }
            home_avi_max_gap = max(home_avi_max_gap, gap);
            if (gap >= 38U) {
                home_avi_sync.gap_over_37++;
            }
        } else if (shown - home_avi_shown > 1U) {
            home_avi_sync.poll_batch++;
        }
        home_avi_shown = shown;
        home_avi_last_shown_tick = now;
    }
    if (now - home_avi_fps_tick >= 1000U) {
#if HOME_AVI_LOG_EN
        u32 timing = bsp_video_deer_frame_timing();
        u32 phases = bsp_video_deer_frame_phases();
        u32 de_phases = bsp_video_deer_frame_de_phases();
        u32 io_phases = bsp_video_deer_frame_io_phases();
        u32 total_io = bsp_video_deer_frame_total_io();
        printf("[HOME_AVI] shown=%u ms=%u gap_max=%u frame_ms=%u overlay_ms=%u prep_ms=%u de_ms=%u cache_ms=%u de_wait_ms=%u dma_prep=%u de_prep=%u\n",
               shown - home_avi_fps_last, now - home_avi_fps_tick, home_avi_max_gap,
               timing >> 16, timing & 0xffffU, phases >> 16, phases & 0xffffU,
               de_phases >> 16, de_phases & 0xffffU, bsp_video_deer_frame_prep_overlap(),
               bsp_video_deer_frame_de_overlap());
        printf("[HOME_SYNC] poll_gap_ms=%u..%u queued=%u long=%u batch=%u jpeg_ms=%u write_ms=%u ready_ms=%u dma_jpeg=%u\n",
               home_avi_sync.min_gap, home_avi_max_gap,
               home_avi_queued - home_avi_queued_last, home_avi_sync.gap_over_37,
               home_avi_sync.poll_batch, io_phases >> 16, io_phases & 0xffffU,
               total_io >> 16, bsp_video_deer_frame_jpeg_overlap());
#endif //HOME_AVI_LOG_EN
        home_avi_queued_last = home_avi_queued;
        memset(&home_avi_sync, 0, sizeof(home_avi_sync));
        home_avi_fps_tick = now;
        home_avi_fps_last = shown;
        home_avi_max_gap = 0;
    }
}

static void home_avi_process(void)
{
    if (!home_avi_started) {
        if (!tft_rgb_video_acquire()) {
            return;
        }
        if (!func_user_home_avi_overlay_prepare(func_cb.frm_main) || !bsp_video_deer_start()) {
            printf("[HOME_AVI] JPEG sequence start failed\n");
            home_avi_stop();
            return;
        }

        home_avi_fps_tick = tick_get();
        home_avi_fps_last = tft_rgb_video_latched();
        home_avi_shown = home_avi_fps_last;
        home_avi_last_shown_tick = home_avi_fps_tick;
        home_avi_queued_last = 0;
        memset(&home_avi_sync, 0, sizeof(home_avi_sync));
        home_avi_max_gap = 0;
        home_avi_started = true;
        printf("[HOME_AVI] 480x480 %u fps, JPEG sequence, LCD paced\n", HOME_DEER_FPS);
    }

    u32 now = tick_get();
    home_avi_report(now);
    if (home_avi_target) {
        bsp_deer_status_t status = bsp_video_deer_status();
        if (status == BSP_DEER_FAILED) {
            home_avi_stop();
            return;
        }
        if (status != BSP_DEER_READY) {
            return;
        }
        // 后台帧就绪后提前排队，由下一次 LCD 帧边界换帧。
        // LCD 刷新率高于动画出帧率时，没有新帧就会继续显示上一帧。
        // 若希望每次刷新都显示新帧，应使 LCD 刷新率与目标动画帧率匹配，且后台帧能按时就绪。
        if (!tft_rgb_video_publish(home_avi_target)) {
            return;
        }
        home_avi_target = NULL;
        if (++home_avi_queued == 1U) {
            printf("[HOME_AVI] first frame queued\n");
        }
    }

    home_avi_target = tft_rgb_video_acquire();
    if (home_avi_target && !bsp_video_deer_request(home_avi_target, compo_page_move_get_offset(&home_ptm))) {
        printf("[HOME_AVI] frame request failed\n");
        home_avi_stop();
    }
}
#endif

#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
static bool home_ov_active;
static bool home_ov_prepared;
static bool home_ov_asleep;
static s16 home_ov_last_offset;
static u32 home_ov_prep_ms;

// 每秒诊断统计: 判断卡是因为 prepare 失败、翻页没提交, 还是合成本身耗时大
static u32 home_ov_stat_tick;
static u32 home_ov_stat_req;
static u32 home_ov_stat_comp;
static u32 home_ov_stat_pub;
static u32 home_ov_stat_acq_fail;
static u32 home_ov_stat_pub_fail;
static u32 home_ov_stat_comp_ms;
static u32 home_ov_stat_comp_ms_max;
static u32 home_ov_stat_prep_wait;
static u32 home_ov_stat_shown_last;

static void home_ov_stat_reset(void)
{
    home_ov_stat_tick = tick_get();
    home_ov_stat_req = 0;
    home_ov_stat_comp = 0;
    home_ov_stat_pub = 0;
    home_ov_stat_acq_fail = 0;
    home_ov_stat_pub_fail = 0;
    home_ov_stat_comp_ms = 0;
    home_ov_stat_comp_ms_max = 0;
    home_ov_stat_prep_wait = 0;
    home_ov_stat_shown_last = tft_rgb_video_latched();
}

static void home_ov_report(s16 offset)
{
    u32 now = tick_get();
    if ((u32)(now - home_ov_stat_tick) < 1000U) {
        return;
    }
    u32 shown = tft_rgb_video_latched();
    printf("[HOME_OV] de=%d prep=%d off=%d req=%u comp=%u pub=%u acq_fail=%u pub_fail=%u comp_ms=%u/%u prep_wait=%u shown=%u\n",
           func_user_home_overlay_de_active(), home_ov_prepared, offset,
           home_ov_stat_req, home_ov_stat_comp, home_ov_stat_pub,
           home_ov_stat_acq_fail, home_ov_stat_pub_fail,
           home_ov_stat_comp_ms, home_ov_stat_comp_ms_max,
           home_ov_stat_prep_wait, shown - home_ov_stat_shown_last);
    home_ov_stat_tick = now;
    home_ov_stat_req = 0;
    home_ov_stat_comp = 0;
    home_ov_stat_pub = 0;
    home_ov_stat_acq_fail = 0;
    home_ov_stat_pub_fail = 0;
    home_ov_stat_comp_ms = 0;
    home_ov_stat_comp_ms_max = 0;
    home_ov_stat_prep_wait = 0;
    home_ov_stat_shown_last = shown;
}

static void home_ov_start(void)
{
    home_ov_active = true;
    home_ov_prepared = false;
    home_ov_asleep = false;
    home_ov_last_offset = 0x7fff;
    home_ov_prep_ms = 0;
    home_ov_stat_reset();
    printf("[HOME_OV] start\n");
    tft_rgb_video_mode(true);
}

static void home_ov_stop(void)
{
    if (!home_ov_active) {
        return;
    }
    func_user_home_overlay_release();
    home_ov_active = false;
    home_ov_prepared = false;
    tft_rgb_video_mode(false);
}

static void home_ov_process(void)
{
    if (!home_ov_active) {
        return;
    }
    if (sys_cb.gui_sleep_sta) {
        home_ov_asleep = true;
        return;
    }
    if (home_ov_asleep) {
        // 休眠/唤醒后 PSRAM 与显示帧内容可能已失效, 重新准备 overlay
        home_ov_asleep = false;
        home_ov_prepared = false;
        home_ov_last_offset = 0x7fff;
        func_user_home_overlay_release();
        tft_rgb_video_mode(true);
        home_ov_stat_reset();
    }

    if (!home_ov_prepared) {
        s16 wait_offset = compo_page_move_get_offset(&home_ptm);
        // 等当前 GUI 绘制结束(rgb_db_state == IDLE)再渲染 overlay/背景
        if (tft_rgb_video_acquire() == NULL) {
            home_ov_stat_prep_wait++;
            home_ov_report(wait_offset);
            return;
        }
        s16 offset = compo_page_move_get_offset(&home_ptm);
        u32 t0 = tick_get();
        if (!func_user_home_overlay_prepare(func_cb.frm_main, offset)) {
            printf("[HOME_OV] prepare failed, fallback to full draw\n");
            home_ov_stop();
            return;
        }
        home_ov_prep_ms = tick_get() - t0;
        printf("[HOME_OV] prepare ok ms=%u de=%d\n", home_ov_prep_ms, func_user_home_overlay_de_active());
        home_ov_prepared = true;
        home_ov_last_offset = 0x7fff;
    }

    s16 offset = compo_page_move_get_offset(&home_ptm);
    if (offset != home_ov_last_offset) {
        home_ov_stat_req++;
        void *target = tft_rgb_video_acquire();
        if (target == NULL) {
            home_ov_stat_acq_fail++;
        } else {
            u32 t0 = tick_get();
            bool composed = func_user_home_overlay_compose(target, offset);
            u32 dt = tick_get() - t0;
            home_ov_stat_comp++;
            home_ov_stat_comp_ms += dt;
            if (dt > home_ov_stat_comp_ms_max) {
                home_ov_stat_comp_ms_max = dt;
            }
            if (composed) {
                if (tft_rgb_video_publish(target)) {
                    home_ov_stat_pub++;
                    home_ov_last_offset = offset;
                } else {
                    home_ov_stat_pub_fail++;
                }
            }
        }
    }
    home_ov_report(offset);
}
#endif

//主页功能事件处理
static void func_clock_process(void)
{
#if HOME_AVI_ENABLED
    if (home_avi_active) {
        if (!sys_cb.gui_sleep_sta) {
            compo_page_move_process(&home_ptm);
            func_clock_page_update();
        }
        func_process();
        if (!sys_cb.gui_sleep_sta) {
            home_avi_process();
        }
        return;
    }
#endif
#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
    if (home_ov_active) {
        if (!sys_cb.gui_sleep_sta) {
            compo_page_move_process(&home_ptm);
            func_clock_page_update();
        }
        func_process();
        if (!sys_cb.gui_sleep_sta) {
            home_ov_process();
        }
        return;
    }
#endif
    compo_page_move_process(&home_ptm);     //控件跟手翻页 + 松手吸附
    func_clock_page_update();
    func_process();                          //刷新UI
}

//主页功能消息处理
static void func_clock_message(size_msg_t msg)
{
    switch (msg) {
    case MSG_CTP_TOUCH:
        //开始拖动，翻页由 compo_page_move_process 处理
        compo_page_move_touch_handler(&home_ptm);
        break;

    case MSG_CTP_SHORT_LEFT:
    case MSG_CTP_SHORT_RIGHT:
        //主页内部翻页，屏蔽通用的左右滑切任务
        break;

    case MSG_QDEC_FORWARD:
        compo_page_move_set_by_pages(&home_ptm, 1);
        break;

    case MSG_QDEC_BACKWARD:
        compo_page_move_set_by_pages(&home_ptm, -1);
        break;

    default:
        func_message(msg);
        break;
    }
}

//进入主页功能
void func_clock_enter(void)
{
    func_cb.flag_sort = false;                      //主页不属于快捷翻页页面
    func_cb.f_cb = func_zalloc(sizeof(f_clock_t));
    func_cb.frm_main = func_clock_form_create();

    page_move_info_t info = {
        .title_used         = false,
        .dir                = 1,                    //1: 横向翻页
        .page_size          = GUI_SCREEN_WIDTH,     //每页宽 = 一屏
        .page_count         = HOME_PAGE_CNT,
        .jump_perc          = 20,                   //拖动超过 20% 吸附到下一页
        .quick_jump_perc    = 100,                  //快速滑动直接整页
        .up_over_perc       = 0,
        .down_over_perc     = 0,
        .down_spring_perc   = 0,
        .anim_time_ms       = 0,
    };
    compo_page_move_init(&home_ptm, func_cb.frm_main->page_body, &info);

    home_page_idx = 0;
    func_user_home_page_set(0);
#if HOME_AVI_ENABLED
    home_avi_start();
#endif
#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
    home_ov_start();
#endif
}

//退出主页功能
void func_clock_exit(void)
{
#if HOME_AVI_ENABLED
    home_avi_stop();
#endif
#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
    home_ov_stop();
#endif
    func_cb.last = FUNC_CLOCK;
}

//主页功能
void func_clock(void)
{
    printf("%s\n", __func__);
    func_clock_enter();
    while (func_cb.sta == FUNC_CLOCK) {
        func_clock_process();
        func_clock_message(msg_dequeue());
    }
    func_clock_exit();
}
