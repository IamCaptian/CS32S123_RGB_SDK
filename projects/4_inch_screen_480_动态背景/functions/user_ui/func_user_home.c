#include "include.h"
#include "func_user_home.h"
#include "api_gpdma.h"
#include <stdint.h>

//---------------- 主页布局参数（按实际设计调整） ----------------
#define HOME_PAGE_CNT           4
#define NAVBAR_BAR_W            432
#define NAVBAR_BAR_H            64
#define NAVBAR_BAR_CY           (GUI_SCREEN_HEIGHT - NAVBAR_BAR_H / 2)     //底部对齐
#define TAB_ICON_STEP           (NAVBAR_BAR_W / HOME_PAGE_CNT)
#define TAB_ICON_X(i)           (GUI_SCREEN_CENTER_X - NAVBAR_BAR_W / 2 + TAB_ICON_STEP / 2 + (i) * TAB_ICON_STEP)

//页内按钮布局：2x2 排列（相对页面中心偏移）
#define BTN_GRID_X_OFS          110
#define BTN_GRID_Y_OFS          90
#define BTN_ALPHA               160                 //按钮透明度(0~255)

//底部导航图标：未选中 / 选中（顺序：主页、场景、设备、空调）
static const u32 home_tab_unsel[HOME_PAGE_CNT] = {
    UI_BUF_NAVBAR_HOME_UNSEL_BIN,
    UI_BUF_NAVBAR_SC_UNSEL_BIN,
    UI_BUF_NAVBAR_DEV_UNSEL_BIN,
    UI_BUF_NAVBAR_AC_UNSEL_BIN,
};
static const u32 home_tab_sel[HOME_PAGE_CNT] = {
    UI_BUF_NAVBAR_HOME_SEL_BIN,
    UI_BUF_NAVBAR_SC_SEL_BIN,
    UI_BUF_NAVBAR_DEV_SEL_BIN,
    UI_BUF_NAVBAR_AC_SEL_BIN,
};

static widget_icon_t *home_tab_icon[HOME_PAGE_CNT];

//每页按钮上叠加的图标（按 2x2 顺序）
static const u32 home_btn_icon[4] = {
    UI_BUF_BTN_SC_AWAY_ICON_BIN,
    UI_BUF_BTN_SC_HOME_ICON_BIN,
    UI_BUF_BTN_SC_MOVIE_ICON_BIN,
    UI_BUF_BTN_SC_NIGHT_ICON_BIN,
};

#if VIDEO_PLAY_EN && TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
#define AVI_CARD_W              204
#define AVI_CARD_H              160
#define AVI_ICON_W              88
#define AVI_ICON_H              88
#define AVI_CARD_VIDEO_ALPHA    (256 - BTN_ALPHA)
#define AVI_OVERLAY_DMA_ROWS    4U
#define AVI_OVERLAY_CACHE_BYTES (44U * 1024U)
#define AVI_RUN_REPEAT          BIT(15)

static u16 *avi_overlay;
static u16 avi_overlay_rows[AVI_OVERLAY_DMA_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u16 avi_overlay_offsets[GUI_SCREEN_HEIGHT + 1U];
static u16 *avi_overlay_cache;
static u16 *avi_de_cache;

// A row is encoded as RGB565 runs or as A8 runs with packed literal bytes.
static u16 avi_overlay_run(const u16 *row, u16 start)
{
    u16 x = start + 1U;
    if (x < GUI_SCREEN_WIDTH && row[x] == row[start]) {
        do {
            x++;
        } while (x < GUI_SCREEN_WIDTH && row[x] == row[start]);
        return AVI_RUN_REPEAT | (x - start);
    }

    while (x < GUI_SCREEN_WIDTH &&
           (x + 1U == GUI_SCREEN_WIDTH || row[x] != row[x + 1U])) {
        x++;
    }
    return x - start;
}

static u16 avi_encode_row(const u16 *row, u16 *encoded)
{
    u16 used = 0;
    for (u16 x = 0; x < GUI_SCREEN_WIDTH;) {
        u16 packet = avi_overlay_run(row, x);
        u16 count = packet & ~AVI_RUN_REPEAT;
        if (encoded) {
            encoded[used] = packet;
        }
        used++;
        if (packet & AVI_RUN_REPEAT) {
            if (encoded) {
                encoded[used] = row[x];
            }
            used++;
        } else {
            if (encoded) {
                memcpy(encoded + used, row + x, count * sizeof(u16));
            }
            used += count;
        }
        x += count;
    }
    return used;
}

static u16 avi_encode_mask_row(const u16 *mask, u16 *encoded)
{
    u16 used = 0;
    for (u16 x = 0; x < GUI_SCREEN_WIDTH;) {
        u16 packet = avi_overlay_run(mask, x);
        u16 count = packet & ~AVI_RUN_REPEAT;
        if (encoded) {
            encoded[used] = packet;
        }
        used++;
        if (packet & AVI_RUN_REPEAT) {
            if (encoded) {
                encoded[used] = mask[x];
            }
            used++;
        } else {
            if (encoded) {
                u8 *literal = (u8 *)(encoded + used);
                for (u16 i = 0; i < count; i++) {
                    literal[i] = (u8)mask[x + i];
                }
                if (count & 1U) {
                    literal[count] = 0;
                }
            }
            used += (count + 1U) / 2U;
        }
        x += count;
    }
    return used;
}

typedef u32 avi_pixel_pair_t __attribute__((may_alias));

static void avi_fill_rgb565(u16 *dst, u16 count, u16 color)
{
    if ((uintptr_t)dst & 2U) {
        *dst++ = color;
        count--;
    }

    avi_pixel_pair_t *pairs = (avi_pixel_pair_t *)dst;
    u32 pair = ((u32)color << 16) | color;
    while (count >= 8U) {
        pairs[0] = pair;
        pairs[1] = pair;
        pairs[2] = pair;
        pairs[3] = pair;
        pairs += 4;
        count -= 8U;
    }
    while (count >= 2U) {
        *pairs++ = pair;
        count -= 2U;
    }
    if (count) {
        *(u16 *)pairs = color;
    }
}

static void avi_decode_overlay_row(u16 *row, const u16 *encoded, const u16 *end, u16 shift)
{
    u16 *dst = row + shift;
    u16 *edge = row + GUI_SCREEN_WIDTH;
    while (encoded != end) {
        u16 packet = *encoded++;
        u16 count = packet & ~AVI_RUN_REPEAT;
        bool repeat = (packet & AVI_RUN_REPEAT) != 0;
        u16 span = min(count, (u16)(edge - dst));
        if (span) {
            if (repeat) {
                avi_fill_rgb565(dst, span, *encoded);
            } else {
                memcpy(dst, encoded, span * sizeof(*dst));
            }
        }
        if (span != count) {
            u16 tail = count - span;
            if (repeat) {
                avi_fill_rgb565(row, tail, *encoded);
            } else {
                memcpy(row, encoded + span, tail * sizeof(*row));
            }
            dst = row + tail;
        } else {
            dst += span;
        }
        encoded += repeat ? 1U : count;
    }
}

void func_user_home_avi_overlay_release(void)
{
    if (avi_overlay_cache) {
        ab_free(avi_overlay_cache);
        avi_overlay_cache = NULL;
    }
    if (avi_de_cache) {
        ab_free(avi_de_cache);
        avi_de_cache = NULL;
    }
    avi_overlay = NULL;
}

static u32 avi_cache_overlay(const u16 *overlay)
{
    u32 words = 0;
    for (u16 y = 0; y < GUI_SCREEN_HEIGHT; y++) {
        const u16 *row = overlay + (u32)y * GUI_SCREEN_WIDTH;
        avi_overlay_offsets[y] = words;
        words += avi_encode_row(row, NULL);
        if (words > AVI_OVERLAY_CACHE_BYTES / sizeof(u16)) {
            return 0;
        }
    }
    avi_overlay_offsets[GUI_SCREEN_HEIGHT] = words;

    u32 bytes = words * sizeof(u16);
    avi_overlay_cache = ab_malloc(bytes);
    if (!avi_overlay_cache) {
        return 0;
    }
    for (u16 y = 0; y < GUI_SCREEN_HEIGHT; y++) {
        const u16 *row = overlay + (u32)y * GUI_SCREEN_WIDTH;
        avi_encode_row(row, avi_overlay_cache + avi_overlay_offsets[y]);
    }
    return bytes;
}

// One-shot RGB565/A8 DE probe. Keep its buffers separate from GUI and LCD.
#define AVI_DE_TEST_WIDTH      16U
#define AVI_DE_TEST_ROWS       2U
#define AVI_DE_TEST_PIXELS     (AVI_DE_TEST_WIDTH * AVI_DE_TEST_ROWS)
#define AVI_DE_TEST_GUARD      32U
#define AVI_DE_DONE            BIT(0)
#define AVI_DE_START           BIT(1)
#define AVI_DE_ENABLE          BIT(0)
#define AVI_DE_RGB565_BLEND    BIT(12)
#define AVI_DE_A8_MASK         BIT(10)

static u16 avi_de_bg[AVI_DE_TEST_PIXELS + AVI_DE_TEST_GUARD * 2U] ALIGNED(64);
static u16 avi_de_fg[AVI_DE_TEST_PIXELS] ALIGNED(64);
static u8 avi_de_mask[AVI_DE_TEST_PIXELS] ALIGNED(64);

static bool avi_de_pixel_matches(u16 pixel, u8 alpha, bool inverted)
{
    u32 level = inverted ? 255U - alpha : alpha;
    if (level == 0U || level == 255U) {
        return pixel == (level == 0U ? 0U : 0xffffU);
    }

    // Accept one RGB565 step of rounding per component.
    int rb = (level * 31U + 127U) / 255U;
    int green = (level * 63U + 127U) / 255U;
    int r = (pixel >> 11) - rb;
    int g = ((pixel >> 5) & 63) - green;
    int b = (pixel & 31) - rb;
    return r >= -1 && r <= 1 && g >= -1 && g <= 1 && b >= -1 && b <= 1;
}

static volatile u32 *const avi_de_regs[] = {
        &DEPAR0, &DEPAR1, &DEPAR2, &DEPAR3, &DEPAR4,
        &DEPAR5, &DEPAR12, &DEPAR13, &DEPAR18, &DEPAR19, &DEARGB,
    };
typedef struct {
    u32 con;
    u32 started_at;
    u32 saved[sizeof(avi_de_regs) / sizeof(avi_de_regs[0])];
} avi_de_job_t;

static bool avi_de_start(avi_de_job_t *job, const u16 *bg, u16 *out,
                         const u16 *fg, const u8 *mask, u16 width, u16 rows)
{
    job->con = DECON;
    if (job->con & AVI_DE_START) {
        return false;
    }
    for (u32 i = 0; i < sizeof(avi_de_regs) / sizeof(avi_de_regs[0]); i++) {
        job->saved[i] = *avi_de_regs[i];
    }

    // RGB565 source/destination plus an A8 mask, as used by the DE blend path.
    u32 size = ((rows - 1U) << 10) | (width - 1U);
    u32 mode = AVI_DE_ENABLE | AVI_DE_RGB565_BLEND | AVI_DE_A8_MASK;
    DEPEND = AVI_DE_DONE;
    DEPAR0 = size;
    DEPAR1 = (u32)fg;
    DEPAR2 = width * sizeof(u16);
    DEPAR3 = (u32)bg;
    DEPAR4 = size;
    DEPAR5 = (u32)out;
    DEPAR12 = width * sizeof(u16);
    DEPAR13 = width * sizeof(u16);
    DEPAR18 = width;
    DEPAR19 = (u32)mask;
    DEARGB = 0xff000000U;
    (void)DEARGB;
    DECON = mode;
    DECON = mode | AVI_DE_START;

    job->started_at = tick_get();
    return true;
}

static u32 avi_de_finish(const avi_de_job_t *job, u32 *wait_ms)
{
    u32 wait_start = tick_get();
    u32 pending;
    do {
        pending = DEPEND;
    } while (!(pending & AVI_DE_DONE) && tick_get() - job->started_at < 4U);
    if (wait_ms) {
        *wait_ms += tick_get() - wait_start;
    }

    DECON = 0;
    DEPEND = AVI_DE_DONE;
    for (u32 i = 0; i < sizeof(avi_de_regs) / sizeof(avi_de_regs[0]); i++) {
        *avi_de_regs[i] = job->saved[i];
    }
    DECON = job->con;
    return pending;
}

// Synchronous path shared by the startup probes and the 16-row fallback.
static u32 avi_de_submit(const u16 *bg, u16 *out, const u16 *fg, const u8 *mask,
                         u16 width, u16 rows, u32 *wait_ms)
{
    avi_de_job_t job;
    if (!avi_de_start(&job, bg, out, fg, mask, width, rows)) {
        return 0;
    }
    return avi_de_finish(&job, wait_ms);
}

static bool avi_de_available;
static bool avi_de_separate;
static bool avi_de_sram_direct;

static void avi_de_alpha_probe(void)
{
    static bool attempted;
    static const u8 alpha[] = {0, 64, 128, 192, 255, 0, 255, 128};
    if (attempted) {
        return;
    }
    attempted = true;

    u32 old_con = DECON;
    if (old_con & AVI_DE_START) {
        printf("[HOME_DE] skip: DE busy con=%08x\n", old_con);
        return;
    }

    printf("[HOME_DE] RGB565+A8 v2 begin\n");
    u16 *bg = avi_de_bg + AVI_DE_TEST_GUARD;
    for (u32 i = 0; i < AVI_DE_TEST_GUARD; i++) {
        avi_de_bg[i] = 0x5aa5;
        bg[AVI_DE_TEST_PIXELS + i] = 0x5aa5;
    }
    for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
        bool inverted = i >= AVI_DE_TEST_WIDTH;
        bg[i] = inverted ? 0xffff : 0;
        avi_de_fg[i] = inverted ? 0 : 0xffff;
        avi_de_mask[i] = alpha[i % sizeof(alpha)];
    }
    dcache_writeback_region(avi_de_bg, sizeof(avi_de_bg));
    dcache_writeback_region(avi_de_fg, sizeof(avi_de_fg));
    dcache_writeback_region(avi_de_mask, sizeof(avi_de_mask));

    u32 pending = avi_de_submit(bg, bg, avi_de_fg, avi_de_mask, AVI_DE_TEST_WIDTH, AVI_DE_TEST_ROWS, NULL);
    dcache_invalidate_region(avi_de_bg, sizeof(avi_de_bg));
    u32 bad = 0;
    u32 guard = 0;
    for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
        bad += !avi_de_pixel_matches(bg[i], avi_de_mask[i], i >= AVI_DE_TEST_WIDTH);
    }
    for (u32 i = 0; i < AVI_DE_TEST_GUARD; i++) {
        guard += (avi_de_bg[i] != 0x5aa5) || (bg[AVI_DE_TEST_PIXELS + i] != 0x5aa5);
    }
    avi_de_available = (pending & AVI_DE_DONE) && !bad && !guard;
    printf("[HOME_DE] RGB565+A8 %s pend=%08x bad=%u guard=%u "
           "row0=%04x/%04x/%04x/%04x/%04x row1=%04x/%04x/%04x/%04x/%04x\n",
           !(pending & AVI_DE_DONE) ? "TIMEOUT" : (bad || guard ? "FAIL" : "PASS"),
           pending, bad, guard, bg[0], bg[1], bg[2], bg[3], bg[4],
           bg[16], bg[17], bg[18], bg[19], bg[20]);
    if (!avi_de_available) {
        return;
    }

    static u16 out[AVI_DE_TEST_PIXELS + AVI_DE_TEST_GUARD * 2U] ALIGNED(64);
    u16 *result = out + AVI_DE_TEST_GUARD;
    for (u32 i = 0; i < AVI_DE_TEST_GUARD; i++) {
        out[i] = 0xa55a;
        result[AVI_DE_TEST_PIXELS + i] = 0xa55a;
    }
    for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
        bg[i] = i >= AVI_DE_TEST_WIDTH ? 0xffff : 0;
        result[i] = 0x5aa5;
    }
    dcache_writeback_region(avi_de_bg, sizeof(avi_de_bg));
    dcache_writeback_region(out, sizeof(out));
    pending = avi_de_submit(bg, result, avi_de_fg, avi_de_mask,
                            AVI_DE_TEST_WIDTH, AVI_DE_TEST_ROWS, NULL);
    dcache_invalidate_region(avi_de_bg, sizeof(avi_de_bg));
    dcache_invalidate_region(out, sizeof(out));
    bad = 0;
    guard = 0;
    for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
        bool inverted = i >= AVI_DE_TEST_WIDTH;
        bad += bg[i] != (inverted ? 0xffff : 0);
        bad += !avi_de_pixel_matches(result[i], avi_de_mask[i], inverted);
    }
    for (u32 i = 0; i < AVI_DE_TEST_GUARD; i++) {
        guard += (out[i] != 0xa55a) || (result[AVI_DE_TEST_PIXELS + i] != 0xa55a);
    }
    avi_de_separate = (pending & AVI_DE_DONE) && !bad && !guard;
    printf("[HOME_DE] separate output %s pend=%08x bad=%u guard=%u\n",
           avi_de_separate ? "PASS" : "FAIL", pending, bad, guard);

    if (!avi_de_separate) {
        return;
    }

    // Check both CPU-to-DE and DE-to-CPU visibility at the same SRAM addresses.
    // Change the input data on a second pass so stale results cannot pass.
    for (u32 pass = 0; pass < 2U; pass++) {
        for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
            bool inverted = (i >= AVI_DE_TEST_WIDTH) ^ (pass != 0U);
            bg[i] = inverted ? 0xffff : 0;
            avi_de_fg[i] = inverted ? 0 : 0xffff;
            avi_de_mask[i] = alpha[(i + pass) % sizeof(alpha)];
            result[i] = 0x39e7;
        }
        // Compiler ordering only. There is no RISC-V fence instruction here.
        asm volatile ("" ::: "memory");
        pending = avi_de_submit(bg, result, avi_de_fg, avi_de_mask,
                                AVI_DE_TEST_WIDTH, AVI_DE_TEST_ROWS, NULL);
        asm volatile ("" ::: "memory");

        bad = 0;
        guard = 0;
        for (u32 i = 0; i < AVI_DE_TEST_PIXELS; i++) {
            bool inverted = (i >= AVI_DE_TEST_WIDTH) ^ (pass != 0U);
            bad += bg[i] != (inverted ? 0xffff : 0);
            bad += !avi_de_pixel_matches(result[i], alpha[(i + pass) % sizeof(alpha)], inverted);
        }
        for (u32 i = 0; i < AVI_DE_TEST_GUARD; i++) {
            guard += (out[i] != 0xa55a) || (result[AVI_DE_TEST_PIXELS + i] != 0xa55a);
        }
        if (!(pending & AVI_DE_DONE) || bad || guard) {
            printf("[HOME_DE] SRAM without cache sync FAIL pass=%u pend=%08x bad=%u guard=%u\n",
                   pass + 1U, pending, bad, guard);
            return;
        }
    }
    avi_de_sram_direct = true;
    printf("[HOME_DE] SRAM without cache sync PASS\n");
}

#define AVI_DE_BLEND_ROWS 16U

static u16 avi_de_color[AVI_DE_BLEND_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u8 avi_de_alpha[AVI_DE_BLEND_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u16 avi_de_result[AVI_DE_BLEND_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u16 avi_de_red[32];
static u16 avi_de_green[64];
static u16 avi_de_blue[32];

static const s16 avi_card_top[2] = {
    GUI_SCREEN_CENTER_Y - BTN_GRID_Y_OFS - AVI_CARD_H / 2,
    GUI_SCREEN_CENTER_Y + BTN_GRID_Y_OFS - AVI_CARD_H / 2,
};
static const s16 avi_card_left[2] = {
    GUI_SCREEN_CENTER_X - BTN_GRID_X_OFS - AVI_CARD_W / 2,
    GUI_SCREEN_CENTER_X + BTN_GRID_X_OFS - AVI_CARD_W / 2,
};

static int avi_card_band(int y)
{
    for (int i = 0; i < 2; i++) {
        if (y >= avi_card_top[i] && y < avi_card_top[i] + AVI_CARD_H) {
            return i;
        }
    }
    return -1;
}

static void avi_de_init_color_tables(void)
{
    // The GUI overlay was drawn over black. Recover straight RGB for card alpha.
    for (u32 i = 0; i < 64U; i++) {
        u32 straight = (i * 255U + BTN_ALPHA / 2U) / BTN_ALPHA;
        avi_de_green[i] = min(straight, 63U) << 5;
        if (i < 32U) {
            avi_de_red[i] = min(straight, 31U) << 11;
            avi_de_blue[i] = min(straight, 31U);
        }
    }
}

#define AVI_DE_CACHE_BYTES (56U * 1024U)

static u16 avi_de_color_offsets[GUI_SCREEN_HEIGHT + 1U];
static u16 avi_de_mask_offsets[GUI_SCREEN_HEIGHT];

static void avi_de_stage_span(u16 *fg, u16 *mask, int left, int right, bool opaque)
{
    for (int x = left; x < right; x++) {
        u16 color = fg[x];
        if (color) {
            mask[x] = opaque ? 255U : BTN_ALPHA;
            if (!opaque) {
                fg[x] = avi_de_red[color >> 11] |
                        avi_de_green[(color >> 5) & 63] |
                        avi_de_blue[color & 31];
            }
        }
    }
}

static void avi_de_prepare_row(u16 *fg, u16 *mask, u16 y)
{
    memset(mask, 0, GUI_SCREEN_WIDTH * sizeof(*mask));
    memcpy(fg, avi_overlay + (u32)y * GUI_SCREEN_WIDTH, GUI_SCREEN_WIDTH * sizeof(*fg));

    int band = avi_card_band(y);
    if (band < 0) {
        if (y >= GUI_SCREEN_HEIGHT - NAVBAR_BAR_H) {
            avi_de_stage_span(fg, mask, 0, GUI_SCREEN_WIDTH, true);
        }
        return;
    }

    bool icon_row = y >= avi_card_top[band] + (AVI_CARD_H - AVI_ICON_H) / 2 &&
                    y < avi_card_top[band] + (AVI_CARD_H + AVI_ICON_H) / 2;
    for (int i = 0; i < 2; i++) {
        int left = avi_card_left[i];
        int right = left + AVI_CARD_W;
        if (icon_row) {
            int icon_left = left + (AVI_CARD_W - AVI_ICON_W) / 2;
            int icon_right = icon_left + AVI_ICON_W;
            avi_de_stage_span(fg, mask, left, icon_left, false);
            avi_de_stage_span(fg, mask, icon_left, icon_right, true);
            avi_de_stage_span(fg, mask, icon_right, right, false);
        } else {
            avi_de_stage_span(fg, mask, left, right, false);
        }
    }
}

static u32 avi_de_cache_overlay(void)
{
    u16 *fg = avi_overlay_rows[0];
    u16 *mask = avi_overlay_rows[1];
    u32 words = 0;

    avi_de_init_color_tables();
    for (u16 y = 0; y < GUI_SCREEN_HEIGHT; y++) {
        avi_de_prepare_row(fg, mask, y);
        avi_de_color_offsets[y] = words;
        words += avi_encode_row(fg, NULL);
        avi_de_mask_offsets[y] = words;
        words += avi_encode_mask_row(mask, NULL);
        if (words > AVI_DE_CACHE_BYTES / sizeof(u16)) {
            return 0;
        }
    }
    avi_de_color_offsets[GUI_SCREEN_HEIGHT] = words;
    avi_de_cache = ab_malloc(words * sizeof(u16));
    if (!avi_de_cache) {
        return 0;
    }

    for (u16 y = 0; y < GUI_SCREEN_HEIGHT; y++) {
        avi_de_prepare_row(fg, mask, y);
        avi_encode_row(fg, avi_de_cache + avi_de_color_offsets[y]);
        avi_encode_mask_row(mask, avi_de_cache + avi_de_mask_offsets[y]);
    }
    return words * sizeof(u16);
}

static void avi_de_decode_mask(u8 *row, const u16 *encoded, const u16 *end, u16 shift)
{
    u8 *dst = row + shift;
    u8 *edge = row + GUI_SCREEN_WIDTH;
    while (encoded != end) {
        u16 packet = *encoded++;
        u16 count = packet & ~AVI_RUN_REPEAT;
        u16 span = min(count, (u16)(edge - dst));
        u16 tail = count - span;

        if (packet & AVI_RUN_REPEAT) {
            u8 alpha = (u8)*encoded++;
            if (span) {
                memset(dst, alpha, span);
            }
            if (tail) {
                memset(row, alpha, tail);
            }
        } else {
            const u8 *literal = (const u8 *)encoded;
            if (span) {
                memcpy(dst, literal, span);
            }
            if (tail) {
                memcpy(row, literal + span, tail);
            }
            encoded += (count + 1U) / 2U;
        }

        dst = tail ? row + tail : dst + span;
    }
}

bool func_user_home_avi_hw_ready(void)
{
    return avi_de_available && avi_de_cache;
}

static bool avi_de_prepare(u16 first_row, u16 rows, s16 offset, u16 plane_row)
{
    if (!func_user_home_avi_hw_ready() || !rows || plane_row + rows > AVI_DE_BLEND_ROWS) {
        return false;
    }

    int shift = offset % GUI_SCREEN_WIDTH;
    if (shift < 0) {
        shift += GUI_SCREEN_WIDTH;
    }
    for (u16 row = 0; row < rows; row++) {
        u16 y = first_row + row;
        u16 *fg = avi_de_color[plane_row + row];
        u8 *mask = avi_de_alpha[plane_row + row];
        const u16 *encoded_color = avi_de_cache + avi_de_color_offsets[y];
        const u16 *encoded_mask = avi_de_cache + avi_de_mask_offsets[y];
        const u16 *encoded_end = avi_de_cache + avi_de_color_offsets[y + 1U];

        // Cards wrap with the page position. The navbar stays in screen coordinates.
        u16 row_shift = shift && avi_card_band(y) >= 0 ? shift : 0;
        avi_decode_overlay_row(fg, encoded_color, encoded_mask, row_shift);
        avi_de_decode_mask(mask, encoded_mask, encoded_end, row_shift);
    }

    return true;
}

bool func_user_home_avi_hw_prepare(u16 first_row, u16 rows, s16 offset)
{
    return avi_de_prepare(first_row, rows, offset, 0);
}

#define AVI_DE_PIPE_ROWS (AVI_DE_BLEND_ROWS / 2U)

static avi_de_job_t avi_de_pipe_job;
static bool avi_de_pipe_disabled;

bool func_user_home_avi_de_pipe_ready(void)
{
    return func_user_home_avi_hw_ready() && avi_de_separate && avi_de_sram_direct && !avi_de_pipe_disabled;
}

bool func_user_home_avi_de_pipe_prepare(u16 first_row, s16 offset, u8 slot)
{
    return avi_de_prepare(first_row, AVI_DE_PIPE_ROWS, offset, slot * AVI_DE_PIPE_ROWS);
}

bool func_user_home_avi_de_pipe_start(u16 *pixels, u8 slot)
{
    u16 plane = slot * AVI_DE_PIPE_ROWS;
    asm volatile ("" ::: "memory");
    bool started = avi_de_start(&avi_de_pipe_job, pixels, avi_de_result[plane],
                               avi_de_color[plane], avi_de_alpha[plane],
                               GUI_SCREEN_WIDTH, AVI_DE_PIPE_ROWS);
    if (!started) {
        avi_de_pipe_disabled = true;
        printf("[HOME_DE] 8-row pipeline start failed\n");
    }
    return started;
}

bool func_user_home_avi_de_pipe_busy(void)
{
    return !(DEPEND & AVI_DE_DONE);
}

u16 *func_user_home_avi_de_pipe_finish(u8 slot, u32 *wait_ms)
{
    u32 pending = avi_de_finish(&avi_de_pipe_job, wait_ms);
    asm volatile ("" ::: "memory");
    if (pending & AVI_DE_DONE) {
        return avi_de_result[slot * AVI_DE_PIPE_ROWS];
    }

    avi_de_pipe_disabled = true;
    printf("[HOME_DE] 8-row pipeline timeout pend=%08x\n", pending);
    return NULL;
}

u16 *func_user_home_avi_hw_blend(u16 *pixels, u16 rows, u32 *cache_ms, u32 *wait_ms)
{
    u32 pixel_bytes = rows * sizeof(avi_de_color[0]);
    u16 *out = avi_de_separate ? avi_de_result[0] : pixels;
    if (!avi_de_separate) {
        memcpy(avi_de_result, pixels, pixel_bytes);
    }
    if (!avi_de_sram_direct) {
        u32 start = tick_get();
        dcache_writeback_region(pixels, pixel_bytes);
        dcache_writeback_region(avi_de_color, pixel_bytes);
        dcache_writeback_region(avi_de_alpha, rows * sizeof(avi_de_alpha[0]));
        *cache_ms += tick_get() - start;
    }
    asm volatile ("" ::: "memory");
    u32 pending = avi_de_submit(pixels, out, &avi_de_color[0][0], &avi_de_alpha[0][0],
                                GUI_SCREEN_WIDTH, rows, wait_ms);
    asm volatile ("" ::: "memory");
    if (!avi_de_sram_direct) {
        u32 start = tick_get();
        dcache_invalidate_region(out, pixel_bytes);
        *cache_ms += tick_get() - start;
    }
    if (pending & AVI_DE_DONE) {
        return out;
    }

    if (!avi_de_separate) {
        memcpy(pixels, avi_de_result, pixel_bytes);
    }
    avi_de_available = false;
    ab_free(avi_de_cache);
    avi_de_cache = NULL;
    avi_cache_overlay(avi_overlay);
    printf("[HOME_DE] CPU fallback pend=%08x\n", pending);
    return NULL;
}

// Render the real cards, icons and navbar once through the GUI, on a black backdrop.
bool func_user_home_avi_overlay_prepare(compo_form_t *frm)
{
    u16 *overlay = (u16 *)bsp_video_deer_overlay();
    if (overlay == NULL || frm == NULL) {
        return false;
    }

    func_user_home_avi_overlay_release();
    memset(overlay, 0, GUI_SCREEN_WIDTH * GUI_SCREEN_HEIGHT * sizeof(u16));
    widget_set_visible(frm->icon, false);

    bool drawn = tft_rgb_render_gui_to(overlay);
    widget_set_visible(frm->icon, true);
    if (!drawn) {
        return false;
    }
    dcache_invalidate_region(overlay, GUI_SCREEN_WIDTH * GUI_SCREEN_HEIGHT * sizeof(u16));

    os_mutex_gui_take();
    avi_de_alpha_probe();
    os_mutex_gui_release();

    avi_overlay = overlay;
    u32 de_bytes = avi_de_available ? avi_de_cache_overlay() : 0U;
    u32 cache_bytes = de_bytes ? 0U : avi_cache_overlay(overlay);
    printf("[HOME_AVI] overlay rendered; SRAM cache=%u bytes, prepared=%u bytes, blend=%s\n",
           cache_bytes, de_bytes, de_bytes ? "DE/16 SRAM" : "CPU");
    return true;
}

// Scale tables: video contribution for a card that is BTN_ALPHA/255 opaque.
static u8 avi_scale5[32];
static u8 avi_scale6[64];
static bool avi_scale_ready;

static void avi_scale_init(void)
{
    if (avi_scale_ready) {
        return;
    }
    for (int i = 0; i < 32; i++) {
        avi_scale5[i] = (u8)((i * AVI_CARD_VIDEO_ALPHA) >> 8);
    }
    for (int i = 0; i < 64; i++) {
        avi_scale6[i] = (u8)((i * AVI_CARD_VIDEO_ALPHA) >> 8);
    }
    avi_scale_ready = true;
}

static u16 avi_blend_px(u16 v, u16 o)
{
    if (o == 0) {
        return v;
    }
    u32 r = ((o >> 11) & 0x1F) + avi_scale5[(v >> 11) & 0x1F];
    u32 g = ((o >> 5) & 0x3F) + avi_scale6[(v >> 5) & 0x3F];
    u32 b = (o & 0x1F) + avi_scale5[v & 0x1F];
    return (u16)((r << 11) | (g << 5) | b);
}

static void avi_blend_span(u16 *dst, const u16 *ov, int sx, int count)
{
    // The staged row is word-aligned; handle an odd clipped start first.
    if ((sx & 1) && count > 0) {
        *dst = avi_blend_px(*dst, ov[sx]);
        dst++;
        sx++;
        count--;
    }
    const u32 *src = (const u32 *)(ov + sx);
    while (count >= 2) {
        u32 pair = *src++;
        dst[0] = avi_blend_px(dst[0], (u16)pair);
        dst[1] = avi_blend_px(dst[1], (u16)(pair >> 16));
        dst += 2;
        sx += 2;
        count -= 2;
    }
    if (count) {
        *dst = avi_blend_px(*dst, ov[sx]);
    }
}

static void avi_copy_span(u16 *dst, const u16 *ov, int sx, int count)
{
    while (count-- > 0) {
        u16 o = ov[sx++];
        if (o != 0) {
            *dst = o;
        }
        dst++;
    }
}

// Fold the GUI overlay into one strip of decoded video. Cards keep their transparency,
// the icon artwork and the navbar stay opaque, everything else is untouched video.
void func_user_home_avi_blend(u16 *pixels, u16 first_row, u16 rows, s16 page_offset)
{
    const u16 *overlay = avi_overlay;
    if (overlay == NULL) {
        return;
    }
    avi_scale_init();

    const int off = page_offset % GUI_SCREEN_WIDTH;
    u16 staged_from = 0;
    u16 staged_until = 0;

    for (u16 row = 0; row < rows; row++, pixels += GUI_SCREEN_WIDTH) {
        int y = first_row + row;
        int band = avi_card_band(y);

        bool navbar = y >= GUI_SCREEN_HEIGHT - NAVBAR_BAR_H;
        if (band < 0 && !navbar) {
            continue;
        }
        const u16 *ov_row;
        if (avi_overlay_cache) {
            avi_decode_overlay_row(avi_overlay_rows[0], avi_overlay_cache + avi_overlay_offsets[y],
                                   avi_overlay_cache + avi_overlay_offsets[y + 1U], 0U);
            ov_row = avi_overlay_rows[0];
        } else {
            if (row >= staged_until) {
                u16 remaining = rows - row;
                u16 count = remaining < AVI_OVERLAY_DMA_ROWS ? remaining : AVI_OVERLAY_DMA_ROWS;
                const u16 *source = overlay + (u32)y * GUI_SCREEN_WIDTH;
                gpdma1_memcpy(avi_overlay_rows, (void *)((u32)source & ~BIT(28)),
                              count * sizeof(avi_overlay_rows[0]));
                staged_from = row;
                staged_until = row + count;
            }
            ov_row = avi_overlay_rows[row - staged_from];
        }

        if (band >= 0) {
            int icon_dy = y - (avi_card_top[band] + AVI_CARD_H / 2);
            bool icon_row = icon_dy >= -AVI_ICON_H / 2 && icon_dy < AVI_ICON_H / 2;

            // Every page repeats the same card layout, so three page origins cover the wrap.
            for (int page = -1; page <= 1; page++) {
                int origin = page * GUI_SCREEN_WIDTH + off;
                for (int i = 0; i < 2; i++) {
                    int left = avi_card_left[i] + origin;
                    int right = avi_card_left[i] + origin + AVI_CARD_W;
                    if (left < 0) {
                        left = 0;
                    }
                    if (right > GUI_SCREEN_WIDTH) {
                        right = GUI_SCREEN_WIDTH;
                    }
                    if (left >= right) {
                        continue;
                    }

                    int icon_l = avi_card_left[i] + origin + AVI_CARD_W / 2 - AVI_ICON_W / 2;
                    int icon_r = icon_l + AVI_ICON_W;
                    u16 *dst = pixels + left;
                    int sx = left - origin;

                    if (icon_row && icon_l < right && icon_r > left) {
                        int b = icon_l < right ? icon_l : right;
                        if (b > left) {
                            avi_blend_span(dst, ov_row, sx, b - left);
                        }
                        int c = icon_l > left ? icon_l : left;
                        int d = icon_r < right ? icon_r : right;
                        if (d > c) {
                            avi_copy_span(dst + (c - left), ov_row, sx + (c - left), d - c);
                        }
                        int e = icon_r > left ? icon_r : left;
                        if (right > e) {
                            avi_blend_span(dst + (e - left), ov_row, sx + (e - left), right - e);
                        }
                    } else {
                        avi_blend_span(dst, ov_row, sx, right - left);
                    }
                }
            }
        } else {
            u16 *dst = pixels;
            for (int x = 0; x < GUI_SCREEN_WIDTH; x++, dst++) {
                u16 ov = ov_row[x];
                if (ov != 0) {
                    *dst = ov;
                }
            }
        }
    }
}
#endif

//设置当前页对应的导航栏选中态
void func_user_home_page_set(u8 idx)
{
    if (idx >= HOME_PAGE_CNT) {
        return;
    }

    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        if (home_tab_icon[i]) {
            widget_icon_set(home_tab_icon[i], (i == idx) ? home_tab_sel[i] : home_tab_unsel[i]);
        }
    }
}

//创建用户主页窗体：固定背景 + 固定导航栏 + 4 页可滑动内容
compo_form_t *func_user_home_form_create(void)
{
    compo_form_t *frm = compo_form_create(true);

    //1) 固定背景：放在窗体最外层 page，不随内容滚动
    compo_form_set_bg(frm, UI_BUF_BGIMG_TEX_BIN);

#if VIDEO_PLAY_EN && TFT_RGB_DOUBLE_BUFFER_TEST && defined(UI_BUF_JPG_DEER_26_JPG)
    mp3_res_play_w4_done();
#endif

    //2) 固定导航栏：背景条 + 4 个页签图标（也在最外层 page）
    widget_icon_t *bar = widget_icon_create(frm->page, UI_BUF_BGIMG_NAVBAR_BIN);
    widget_set_pos(bar, GUI_SCREEN_CENTER_X, NAVBAR_BAR_CY);

    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        home_tab_icon[i] = widget_icon_create(frm->page, home_tab_unsel[i]);
        widget_set_pos(home_tab_icon[i], TAB_ICON_X(i), NAVBAR_BAR_CY);
    }

    //3) 4 页内容：横向排开放在 page_body 上，随翻页滚动
    for (u8 i = 0; i < HOME_PAGE_CNT; i++) {
        s16 cx = GUI_SCREEN_CENTER_X + i * GUI_SCREEN_WIDTH;

        //每页 4 个按钮，2x2 排列：底板(带透明度) + 图标
        for (u8 row = 0; row < 2; row++) {
            for (u8 col = 0; col < 2; col++) {
                u8 idx = row * 2 + col;
                s16 bx = cx + (col ? BTN_GRID_X_OFS : -BTN_GRID_X_OFS);
                s16 by = GUI_SCREEN_CENTER_Y + (row ? BTN_GRID_Y_OFS : -BTN_GRID_Y_OFS);

                //按钮底板
                compo_picturebox_t *btn = compo_picturebox_create(frm, UI_BUF_BGIMG_BTN_BIN);
                compo_picturebox_set_pos(btn, bx, by);
                compo_picturebox_set_alpha(btn, BTN_ALPHA);

                //按钮图标（叠在底板上方）
                compo_picturebox_t *icon = compo_picturebox_create(frm, home_btn_icon[idx]);
                compo_picturebox_set_pos(icon, bx, by);
            }
        }
    }

    return frm;
}
