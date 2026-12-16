#include "include.h"
#include "func_user_home.h"
#include "api_gpdma.h"
#include <stdint.h>

//---------------- 主页布局参数（按实际设计调整） ----------------
#define NAVBAR_BAR_H            64

//页内按钮布局：2x2 排列（相对页面中心偏移）
#define BTN_GRID_X_OFS          110
#define BTN_GRID_Y_OFS          90
#define BTN_ALPHA               160                 //按钮透明度(0~255)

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

//主页 4 页，每页放 4 个示例图标（与 func_clock.c 里的 HOME_PAGE_CNT 保持一致）
#define HOME_PAGE_CNT           4
#define HOME_ICON_X_OFS         180
#define HOME_ICON_Y_OFS         110

static const u32 home_page_icons[HOME_PAGE_CNT][4] = {
    {
        UI_BUF_BTN_SC_AWAY_ICON_BIN,
        UI_BUF_BTN_SC_HOME_ICON_BIN,
        UI_BUF_BTN_SC_MOVIE_ICON_BIN,
        UI_BUF_BTN_SC_NIGHT_ICON_BIN,
    },
    {
        UI_BUF_BTN_DEV_CURT_ICON_BIN,
        UI_BUF_BTN_DEV_ROL_ICON_BIN,
        UI_BUF_BTN_DEV_SUB_POWER_ON_BIN,
        UI_BUF_BTN_DEV_SUB_POWER_OFF_BIN,
    },
    {
        UI_BUF_BTN_SC_SLEEP_ICON_BIN,
        UI_BUF_BTN_SC_WAKE_ICON_BIN,
        UI_BUF_BTN_SW_PEND_OFF_ICON_BIN,
        UI_BUF_BTN_SW_PEND_ON_ICON_BIN,
    },
    {
        UI_BUF_BTN_DEV_HOME__FUN_UP_BIN,
        UI_BUF_BTN_DEV_HOME__FUN_DOWN_BIN,
        UI_BUF_BTN_DEV_SUB_FUN_BACK_BIN,
        UI_BUF_BTN_DEV_SUB_FUN_DOWN_BIN,
    },
};

//设置当前页对应的导航栏选中态（当前无导航栏，保留接口给 func_clock.c 调用）
void func_user_home_page_set(u8 idx)
{
    (void)idx;
}

static compo_picturebox_t *home_icons[HOME_PAGE_CNT][4];

#if HOME_OVERLAY_DRAW_EN && TFT_RGB_DOUBLE_BUFFER_TEST
//---------------- overlay 增量合成（无 AVI 版，仿 4 寸 AVI overlay 方案） ----------------
// 4 寸 AVI overlay: GUI 只渲染一次 overlay 并缓存成行游程数据，之后每帧只把 overlay
// 区域合成到帧缓冲上，不再整帧重绘 GUI。7 寸没有 AVI，省去 JPEG 解码：
//   - 背景层(bgimg_beach)只渲染一次存入辅助画布;
//   - 4 页图标 overlay 各渲染一次, 编码成行游程缓存(PSRAM);
//   - 主页滑动时, 只合成图标带(上下两块 88 行)区域, 其余行保持背景不动;
//   - 页面静止时不产生任何绘制/拷贝。
#define HOME_OV_ICON_MAX            88
#define HOME_OV_BAND_H              HOME_OV_ICON_MAX
#define HOME_OV_BAND_Y0             ((GUI_SCREEN_HEIGHT / 2 - HOME_ICON_Y_OFS) - HOME_OV_BAND_H / 2)
#define HOME_OV_BAND_Y1             ((GUI_SCREEN_HEIGHT / 2 + HOME_ICON_Y_OFS) - HOME_OV_BAND_H / 2)
#define HOME_OV_ROWS                (HOME_OV_BAND_H * 2)
#define HOME_OV_RUN_REPEAT          BIT(15)
// 4-row 双缓冲流水线: DE 处理当前块时, GPDMA1 预取下一块背景, GPDMA0 异步写回上一块
#define HOME_OV_CHUNK_ROWS          4
#define HOME_OV_CHUNKS_PER_BAND     (HOME_OV_BAND_H / HOME_OV_CHUNK_ROWS)
#define HOME_OV_CHUNK_CNT           (HOME_OV_CHUNKS_PER_BAND * 2)
// 4 行一块 8184 字节, 一次 GPDMA 搬运
#define HOME_OV_DMA_CHUNK           16368U
#define HOME_OV_CACHE_WORDS         (192U * 1024U)      // 384KB overlay 行游程缓存

static u16 home_ov_cache_raw[HOME_OV_CACHE_WORDS] AT(.psram_buf.home_ov) ALIGNED(64);
// 该缓存只由 CPU 读写, 走 PSRAM cached 别名访问(不经过 DMA/GPU), 避免 uncached 逐字读很慢
static u16 *home_ov_cache;
static u32 home_ov_offsets[HOME_PAGE_CNT][HOME_OV_ROWS + 1];
// DE 合成工作缓冲(SRAM): rows 双槽乒乓(背景输入/合成结果), color+alpha 作为 DE 前景与 A8 mask
static u16 home_ov_rows[2][HOME_OV_CHUNK_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u16 home_ov_de_color[HOME_OV_CHUNK_ROWS][GUI_SCREEN_WIDTH] ALIGNED(64);
static u8 home_ov_de_alpha[HOME_OV_CHUNK_ROWS][GUI_SCREEN_WIDTH] ALIGNED(32);
static void *home_ov_base;                          // 辅助画布(静态背景层)
static void *home_ov_inited[2];                     // 已用背景初始化过的显示帧
static u8 home_ov_inited_cnt;
static bool home_ov_valid;
static void home_ov_init_frame(void *frame);

static void home_ov_dma_copy(void *dst, const void *src, u32 bytes)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (bytes) {
        u32 n = bytes > HOME_OV_DMA_CHUNK ? HOME_OV_DMA_CHUNK : bytes;
        gpdma1_memcpy(d, (void *)s, n);
        d += n;
        s += n;
        bytes -= n;
    }
}

//---------------- GPDMA0 异步写回(仿 4 寸 AVI 管线) ----------------
#define HOME_OV_DMA0_ENABLE        BIT(0)
#define HOME_OV_DMA0_INTERNAL_OUT  BIT(2)
#define HOME_OV_DMA0_ERROR         BIT(4)
#define HOME_OV_DMA0_DONE          BIT(5)
#define HOME_OV_DMA0_BYTES_SHIFT   10U
#define HOME_OV_DMA0_TIMEOUT_MS    4U

typedef struct {
    u8 *source;
    u8 *target;
    u32 bytes;
    u32 start_tick;
} home_ov_dma0_t;

static bool home_ov_dma0_enabled;

static void home_ov_dma0_finish(home_ov_dma0_t *transfer)
{
    if (!transfer->bytes) {
        return;
    }
    u32 status;
    do {
        status = GPDMA0CON0;
    } while (!(status & (HOME_OV_DMA0_DONE | HOME_OV_DMA0_ERROR)) &&
             tick_get() - transfer->start_tick < HOME_OV_DMA0_TIMEOUT_MS);

    if ((status & (HOME_OV_DMA0_DONE | HOME_OV_DMA0_ERROR)) != HOME_OV_DMA0_DONE) {
        GPDMA0CON0 = 0;
        GPDMA0KICK = HOME_OV_DMA0_DONE | HOME_OV_DMA0_ERROR;
        home_ov_dma0_enabled = false;
        printf("[HOME_OV] DMA0 fallback: %08x\n", status);
        gpdma1_memcpy(transfer->target, transfer->source, transfer->bytes);
    } else {
        GPDMA0KICK = HOME_OV_DMA0_DONE;
    }
    transfer->bytes = 0;
}

static void home_ov_dma0_start(home_ov_dma0_t *transfer, void *dst, const void *src, u32 bytes)
{
    u8 *target = (u8 *)((u32)dst & ~BIT(28));
    if (!home_ov_dma0_enabled) {
        gpdma1_memcpy(target, (void *)src, bytes);
        return;
    }
    transfer->source = (u8 *)((u32)src & ~BIT(28));
    transfer->target = target;
    transfer->bytes = bytes;
    transfer->start_tick = tick_get();
    GPDMA0CON0 = HOME_OV_DMA0_ENABLE | HOME_OV_DMA0_INTERNAL_OUT | (bytes << HOME_OV_DMA0_BYTES_SHIFT);
    GPDMA0ADR0 = DMA_ADR(transfer->source);
    GPDMA0ADR1 = DMA_ADR(target);
    GPDMA0KICK = BIT(0);
}

static u16 home_ov_run_len(const u16 *row, u16 start)
{
    u16 x = start + 1U;
    if (x < GUI_SCREEN_WIDTH && row[x] == row[start]) {
        do {
            x++;
        } while (x < GUI_SCREEN_WIDTH && row[x] == row[start]);
        return (u16)(HOME_OV_RUN_REPEAT | (x - start));
    }
    while (x < GUI_SCREEN_WIDTH &&
           (x + 1U == GUI_SCREEN_WIDTH || row[x] != row[x + 1U])) {
        x++;
    }
    return (u16)(x - start);
}

static bool home_ov_encode_row(const u16 *row, u32 *cursor)
{
    u32 pos = *cursor;
    for (u16 x = 0; x < GUI_SCREEN_WIDTH;) {
        u16 packet = home_ov_run_len(row, x);
        u16 count = packet & ~HOME_OV_RUN_REPEAT;
        if (packet & HOME_OV_RUN_REPEAT) {
            if (pos + 2U > HOME_OV_CACHE_WORDS) {
                return false;
            }
            home_ov_cache[pos++] = packet;
            home_ov_cache[pos++] = row[x];
        } else {
            if (pos + 1U + count > HOME_OV_CACHE_WORDS) {
                return false;
            }
            home_ov_cache[pos++] = packet;
            memcpy(&home_ov_cache[pos], &row[x], (u32)count * sizeof(u16));
            pos += count;
        }
        x += count;
    }
    *cursor = pos;
    return true;
}

static void home_ov_blend_row(u16 *dst, const u16 *enc, const u16 *end, s16 shift)
{
    s32 x = 0;
    while (enc < end) {
        u16 packet = *enc++;
        u16 count = packet & ~HOME_OV_RUN_REPEAT;
        if (packet & HOME_OV_RUN_REPEAT) {
            u16 color = *enc++;
            if (color) {
                s32 sx0 = x + shift;
                s32 sx1 = sx0 + count;
                if (sx1 > 0 && sx0 < GUI_SCREEN_WIDTH) {
                    if (sx0 < 0) {
                        sx0 = 0;
                    }
                    if (sx1 > GUI_SCREEN_WIDTH) {
                        sx1 = GUI_SCREEN_WIDTH;
                    }
                    for (s32 i = sx0; i < sx1; i++) {
                        dst[i] = color;
                    }
                }
            }
        } else {
            const u16 *pix = enc;
            enc += count;
            s32 sx0 = x + shift;
            s32 sx1 = sx0 + count;
            if (sx1 > 0 && sx0 < GUI_SCREEN_WIDTH) {
                s32 c0 = sx0 < 0 ? -sx0 : 0;
                s32 c1 = sx1 > GUI_SCREEN_WIDTH ? GUI_SCREEN_WIDTH - sx0 : count;
                for (s32 i = c0; i < c1; i++) {
                    u16 v = pix[i];
                    if (v) {
                        dst[sx0 + i] = v;
                    }
                }
            }
        }
        x += count;
    }
}

//---------------- DE 硬件合成（RGB565 + A8 mask，in-place） ----------------
#define HOME_OV_DE_DONE             BIT(0)
#define HOME_OV_DE_START            BIT(1)
#define HOME_OV_DE_ENABLE           BIT(0)
#define HOME_OV_DE_RGB565_BLEND     BIT(12)
#define HOME_OV_DE_A8_MASK          BIT(10)
#define HOME_OV_DE_TEST_W           16U
#define HOME_OV_DE_TEST_ROWS        2U
#define HOME_OV_DE_TEST_PIXELS      (HOME_OV_DE_TEST_W * HOME_OV_DE_TEST_ROWS)
#define HOME_OV_DE_TEST_GUARD       32U

static u16 home_ov_de_test_bg[HOME_OV_DE_TEST_PIXELS + HOME_OV_DE_TEST_GUARD * 2U] ALIGNED(64);
static u16 home_ov_de_test_fg[HOME_OV_DE_TEST_PIXELS] ALIGNED(64);
static u8 home_ov_de_test_mask[HOME_OV_DE_TEST_PIXELS] ALIGNED(64);
static bool home_ov_de_available;
static bool home_ov_de_probed;

static bool home_ov_de_pixel_matches(u16 pixel, u8 alpha, bool inverted)
{
    u32 level = inverted ? 255U - alpha : alpha;
    if (level == 0U || level == 255U) {
        return pixel == (level == 0U ? 0U : 0xffffU);
    }
    int rb = (level * 31U + 127U) / 255U;
    int green = (level * 63U + 127U) / 255U;
    int r = (pixel >> 11) - rb;
    int g = ((pixel >> 5) & 63) - green;
    int b = (pixel & 31) - rb;
    return r >= -1 && r <= 1 && g >= -1 && g <= 1 && b >= -1 && b <= 1;
}

static volatile u32 *const home_ov_de_regs[] = {
        &DEPAR0, &DEPAR1, &DEPAR2, &DEPAR3, &DEPAR4,
        &DEPAR5, &DEPAR12, &DEPAR13, &DEPAR18, &DEPAR19, &DEARGB,
};

typedef struct {
    u32 con;
    u32 started_at;
    u32 saved[sizeof(home_ov_de_regs) / sizeof(home_ov_de_regs[0])];
} home_ov_de_job_t;

static bool home_ov_de_start(home_ov_de_job_t *job, const u16 *bg, u16 *out,
                             const u16 *fg, const u8 *mask, u16 width, u16 rows)
{
    job->con = DECON;
    if (job->con & HOME_OV_DE_START) {
        return false;
    }
    for (u32 i = 0; i < sizeof(home_ov_de_regs) / sizeof(home_ov_de_regs[0]); i++) {
        job->saved[i] = *home_ov_de_regs[i];
    }

    u32 size = ((rows - 1U) << 10) | (width - 1U);
    u32 mode = HOME_OV_DE_ENABLE | HOME_OV_DE_RGB565_BLEND | HOME_OV_DE_A8_MASK;
    DEPEND = HOME_OV_DE_DONE;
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
    DECON = mode | HOME_OV_DE_START;

    job->started_at = tick_get();
    return true;
}

static u32 home_ov_de_finish(const home_ov_de_job_t *job, u32 *wait_ms)
{
    u32 wait_start = tick_get();
    u32 pending;
    do {
        pending = DEPEND;
    } while (!(pending & HOME_OV_DE_DONE) && tick_get() - job->started_at < 4U);
    if (wait_ms) {
        *wait_ms += tick_get() - wait_start;
    }

    DECON = 0;
    DEPEND = HOME_OV_DE_DONE;
    for (u32 i = 0; i < sizeof(home_ov_de_regs) / sizeof(home_ov_de_regs[0]); i++) {
        *home_ov_de_regs[i] = job->saved[i];
    }
    DECON = job->con;
    return pending;
}

static u32 home_ov_de_submit(const u16 *bg, u16 *out, const u16 *fg, const u8 *mask,
                             u16 width, u16 rows, u32 *wait_ms)
{
    home_ov_de_job_t job;
    if (!home_ov_de_start(&job, bg, out, fg, mask, width, rows)) {
        return 0;
    }
    return home_ov_de_finish(&job, wait_ms);
}

static void home_ov_de_probe(void)
{
    if (home_ov_de_probed) {
        return;
    }
    static const u8 alpha[] = {0, 64, 128, 192, 255, 0, 255, 128};

    u32 old_con = DECON;
    if (old_con & HOME_OV_DE_START) {
        printf("[HOME_OV-DE] skip: DE busy con=%08x\n", old_con);
        return;
    }
    home_ov_de_probed = true;

    u16 *bg = home_ov_de_test_bg + HOME_OV_DE_TEST_GUARD;
    for (u32 i = 0; i < HOME_OV_DE_TEST_GUARD; i++) {
        home_ov_de_test_bg[i] = 0x5aa5;
        bg[HOME_OV_DE_TEST_PIXELS + i] = 0x5aa5;
    }
    for (u32 i = 0; i < HOME_OV_DE_TEST_PIXELS; i++) {
        bool inverted = i >= HOME_OV_DE_TEST_W;
        bg[i] = inverted ? 0xffff : 0;
        home_ov_de_test_fg[i] = inverted ? 0 : 0xffff;
        home_ov_de_test_mask[i] = alpha[i % sizeof(alpha)];
    }
    dcache_writeback_region(home_ov_de_test_bg, sizeof(home_ov_de_test_bg));
    dcache_writeback_region(home_ov_de_test_fg, sizeof(home_ov_de_test_fg));
    dcache_writeback_region(home_ov_de_test_mask, sizeof(home_ov_de_test_mask));

    u32 pending = home_ov_de_submit(bg, bg, home_ov_de_test_fg, home_ov_de_test_mask,
                                    HOME_OV_DE_TEST_W, HOME_OV_DE_TEST_ROWS, NULL);
    dcache_invalidate_region(home_ov_de_test_bg, sizeof(home_ov_de_test_bg));
    u32 bad = 0;
    u32 guard = 0;
    for (u32 i = 0; i < HOME_OV_DE_TEST_PIXELS; i++) {
        bad += !home_ov_de_pixel_matches(bg[i], home_ov_de_test_mask[i], i >= HOME_OV_DE_TEST_W);
    }
    for (u32 i = 0; i < HOME_OV_DE_TEST_GUARD; i++) {
        guard += (home_ov_de_test_bg[i] != 0x5aa5) ||
                 (bg[HOME_OV_DE_TEST_PIXELS + i] != 0x5aa5);
    }
    home_ov_de_available = (pending & HOME_OV_DE_DONE) && !bad && !guard;
    printf("[HOME_OV-DE] RGB565+A8 in-place %s pend=%08x bad=%u guard=%u\n",
           !(pending & HOME_OV_DE_DONE) ? "TIMEOUT" : (bad || guard ? "FAIL" : "PASS"),
           pending, bad, guard);
}

bool func_user_home_overlay_de_active(void)
{
    return home_ov_de_available;
}

// 解码一页的一行 overlay 到 DE 的 color + alpha mask
static void home_ov_de_row(u16 *color, u8 *mask, const u16 *enc, const u16 *end, s16 shift)
{
    s32 x = 0;
    while (enc < end) {
        u16 packet = *enc++;
        u16 count = packet & ~HOME_OV_RUN_REPEAT;
        if (packet & HOME_OV_RUN_REPEAT) {
            u16 c = *enc++;
            if (c) {
                s32 sx0 = x + shift;
                s32 sx1 = sx0 + count;
                if (sx1 > 0 && sx0 < GUI_SCREEN_WIDTH) {
                    if (sx0 < 0) {
                        sx0 = 0;
                    }
                    if (sx1 > GUI_SCREEN_WIDTH) {
                        sx1 = GUI_SCREEN_WIDTH;
                    }
                    for (s32 i = sx0; i < sx1; i++) {
                        color[i] = c;
                        mask[i] = 255;
                    }
                }
            }
        } else {
            const u16 *pix = enc;
            enc += count;
            s32 sx0 = x + shift;
            s32 sx1 = sx0 + count;
            if (sx1 > 0 && sx0 < GUI_SCREEN_WIDTH) {
                s32 c0 = sx0 < 0 ? -sx0 : 0;
                s32 c1 = sx1 > GUI_SCREEN_WIDTH ? GUI_SCREEN_WIDTH - sx0 : count;
                for (s32 i = c0; i < c1; i++) {
                    u16 v = pix[i];
                    if (v) {
                        color[sx0 + i] = v;
                        mask[sx0 + i] = 255;
                    }
                }
            }
        }
        x += count;
    }
}

// CPU 路径: 直接叠加到背景行上
static void home_ov_cpu_rows(u16 rows_buf[][GUI_SCREEN_WIDTH], s16 page_offset,
                             u8 band, u16 band_r, u16 rows)
{
    for (s16 p = 0; p < HOME_PAGE_CNT; p++) {
        s16 shift = (s16)(p * GUI_SCREEN_WIDTH + page_offset);
        if (shift <= -GUI_SCREEN_WIDTH || shift >= GUI_SCREEN_WIDTH) {
            continue;
        }
        for (u16 i = 0; i < rows; i++) {
            u16 ridx = (u16)(band * HOME_OV_BAND_H + band_r + i);
            const u16 *enc = &home_ov_cache[home_ov_offsets[p][ridx]];
            const u16 *end = &home_ov_cache[home_ov_offsets[p][ridx + 1]];
            if (enc < end) {
                home_ov_blend_row(rows_buf[i], enc, end, shift);
            }
        }
    }
}

// DE 路径: 准备 color + alpha mask 行
static void home_ov_de_prepare_rows(s16 page_offset, u8 band, u16 band_r, u16 rows)
{
    const u32 color_bytes = (u32)rows * GUI_SCREEN_WIDTH * sizeof(u16);
    const u32 mask_bytes = (u32)rows * GUI_SCREEN_WIDTH;
    memset(&home_ov_de_color[0][0], 0, color_bytes);
    memset(&home_ov_de_alpha[0][0], 0, mask_bytes);
    for (s16 p = 0; p < HOME_PAGE_CNT; p++) {
        s16 shift = (s16)(p * GUI_SCREEN_WIDTH + page_offset);
        if (shift <= -GUI_SCREEN_WIDTH || shift >= GUI_SCREEN_WIDTH) {
            continue;
        }
        for (u16 i = 0; i < rows; i++) {
            u16 ridx = (u16)(band * HOME_OV_BAND_H + band_r + i);
            const u16 *enc = &home_ov_cache[home_ov_offsets[p][ridx]];
            const u16 *end = &home_ov_cache[home_ov_offsets[p][ridx + 1]];
            if (enc < end) {
                home_ov_de_row(home_ov_de_color[i], home_ov_de_alpha[i], enc, end, shift);
            }
        }
    }
}

bool func_user_home_overlay_prepare(compo_form_t *frm, s16 page_offset)
{
    if (frm == NULL || frm->page_body == NULL || frm->icon == NULL) {
        return false;
    }
    void *base = tft_rgb_aux_frame();
    if (base == NULL) {
        return false;
    }
    home_ov_cache = (u16 *)((u32)home_ov_cache_raw | BIT(28));
    home_ov_base = base;
    home_ov_inited_cnt = 0;
    home_ov_valid = false;
    home_ov_dma0_enabled = true;

    u32 cached = 0;
    bool ok = true;
    const u32 row_bytes = GUI_SCREEN_WIDTH * sizeof(u16);

    // 逐页把该页移到屏幕位置后渲染 overlay（每页缓存按本地坐标存储）
    widget_set_visible(frm->icon, false);

    for (u8 p = 0; p < HOME_PAGE_CNT && ok; p++) {
        for (u8 q = 0; q < HOME_PAGE_CNT; q++) {
            for (u8 i = 0; i < 4; i++) {
                if (home_icons[q][i]) {
                    compo_picturebox_set_visible(home_icons[q][i], q == p);
                }
            }
        }
        widget_page_set_client(frm->page_body, -(s16)(p * GUI_SCREEN_WIDTH), 0);
        // 清空两条图标带为黑色(透明)
        memset((u8 *)base + (u32)HOME_OV_BAND_Y0 * row_bytes, 0, (u32)HOME_OV_BAND_H * row_bytes);
        memset((u8 *)base + (u32)HOME_OV_BAND_Y1 * row_bytes, 0, (u32)HOME_OV_BAND_H * row_bytes);
        dcache_writeback_region((u8 *)base + (u32)HOME_OV_BAND_Y0 * row_bytes, (u32)HOME_OV_BAND_H * row_bytes);
        dcache_writeback_region((u8 *)base + (u32)HOME_OV_BAND_Y1 * row_bytes, (u32)HOME_OV_BAND_H * row_bytes);
        u32 render_t0 = tick_get();
        bool rendered = tft_rgb_render_gui_to(base);
        u32 render_ms = tick_get() - render_t0;
        if (!rendered) {
            printf("[HOME_OV] GUI overlay render failed page=%u ms=%u\n", p, render_ms);
            ok = false;
            break;
        }
        if (render_ms >= 80U) {
            printf("[HOME_OV] page=%u render=%ums\n", p, render_ms);
        }
        dcache_invalidate_region((u8 *)base + (u32)HOME_OV_BAND_Y0 * row_bytes, (u32)HOME_OV_BAND_H * row_bytes);
        dcache_invalidate_region((u8 *)base + (u32)HOME_OV_BAND_Y1 * row_bytes, (u32)HOME_OV_BAND_H * row_bytes);

        home_ov_offsets[p][0] = cached;
        const u8 *base_phys = (const u8 *)((u32)base & ~BIT(28));
        for (u8 band = 0; band < 2 && ok; band++) {
            u16 band_y = (band == 0) ? HOME_OV_BAND_Y0 : HOME_OV_BAND_Y1;
            for (u16 r = 0; r < HOME_OV_BAND_H && ok; r += HOME_OV_CHUNK_ROWS) {
                u16 rows = HOME_OV_BAND_H - r;
                if (rows > HOME_OV_CHUNK_ROWS) {
                    rows = HOME_OV_CHUNK_ROWS;
                }
                home_ov_dma_copy(&home_ov_rows[0][0][0],
                                 base_phys + (u32)(band_y + r) * row_bytes,
                                 (u32)rows * row_bytes);
                for (u16 i = 0; i < rows; i++) {
                    ok = home_ov_encode_row(home_ov_rows[0][i], &cached);
                    if (!ok) {
                        printf("[HOME_OV] cache overflow page=%u used=%u/%u words\n",
                               p, cached, HOME_OV_CACHE_WORDS);
                        break;
                    }
                    home_ov_offsets[p][band * HOME_OV_BAND_H + r + i + 1] = cached;
                }
            }
        }
    }

    // 渲染静态背景层
    if (ok) {
        for (u8 p = 0; p < HOME_PAGE_CNT; p++) {
            for (u8 i = 0; i < 4; i++) {
                if (home_icons[p][i]) {
                    compo_picturebox_set_visible(home_icons[p][i], false);
                }
            }
        }
        widget_set_visible(frm->icon, true);
        u32 frame_bytes = (u32)GUI_SCREEN_WIDTH * GUI_SCREEN_HEIGHT * sizeof(u16);
        memset(base, 0, frame_bytes);
        dcache_writeback_region(base, frame_bytes);
        u32 bg_t0 = tick_get();
        ok = tft_rgb_render_gui_to(base);
        u32 bg_ms = tick_get() - bg_t0;
        dcache_invalidate_region(base, frame_bytes);
        printf("[HOME_OV] background render %s ms=%u\n", ok ? "ok" : "failed", bg_ms);
        if (!ok) {
            printf("[HOME_OV] GUI background render failed\n");
        }
        if (ok) {
            // 预铺两块显示帧的静态背景, 避免滑动时第一次用另一帧触发整帧拷贝卡顿
            for (u32 i = 0; i < 2; i++) {
                home_ov_init_frame((void *)tft_rgb_video_frame(i));
            }
        }
    }

    // 恢复控件可见性/翻页偏移
    for (u8 p = 0; p < HOME_PAGE_CNT; p++) {
        for (u8 i = 0; i < 4; i++) {
            if (home_icons[p][i]) {
                compo_picturebox_set_visible(home_icons[p][i], true);
            }
        }
    }
    widget_set_visible(frm->icon, true);
    widget_page_set_client(frm->page_body, page_offset, 0);

    if (!ok) {
        printf("[HOME_OV] prepare failed\n");
        func_user_home_overlay_release();
        return false;
    }
    os_mutex_gui_take();
    home_ov_de_probe();
    os_mutex_gui_release();
    home_ov_valid = true;
    printf("[HOME_OV] overlay cache=%u bytes, blend=%s\n",
           cached * sizeof(u16), home_ov_de_available ? "DE" : "CPU");
    return true;
}

void func_user_home_overlay_release(void)
{
    home_ov_valid = false;
    home_ov_base = NULL;
    home_ov_inited_cnt = 0;
}

// 每个显示帧首次使用前整帧铺一次静态背景(也可在 prepare 阶段预铺, 避免滑动首帧卡顿)
static void home_ov_init_frame(void *frame)
{
    if (frame == NULL || home_ov_base == NULL) {
        return;
    }
    for (u8 i = 0; i < home_ov_inited_cnt; i++) {
        if (home_ov_inited[i] == frame) {
            return;
        }
    }
    const u32 row_bytes = GUI_SCREEN_WIDTH * sizeof(u16);
    u8 *dst_phys = (u8 *)((u32)frame & ~BIT(28));
    const u8 *base_phys = (const u8 *)((u32)home_ov_base & ~BIT(28));
    for (u16 y = 0; y < GUI_SCREEN_HEIGHT; y += HOME_OV_CHUNK_ROWS) {
        u16 rows = GUI_SCREEN_HEIGHT - y;
        if (rows > HOME_OV_CHUNK_ROWS) {
            rows = HOME_OV_CHUNK_ROWS;
        }
        home_ov_dma_copy(&home_ov_rows[0][0][0], base_phys + (u32)y * row_bytes, (u32)rows * row_bytes);
        home_ov_dma_copy(dst_phys + (u32)y * row_bytes, &home_ov_rows[0][0][0], (u32)rows * row_bytes);
    }
    if (home_ov_inited_cnt < 2) {
        home_ov_inited[home_ov_inited_cnt++] = frame;
    }
}

static u32 home_ov_chunk_offset(u32 ci, u32 row_bytes)
{
    u8 band = (u8)(ci / HOME_OV_CHUNKS_PER_BAND);
    u16 r = (u16)((ci % HOME_OV_CHUNKS_PER_BAND) * HOME_OV_CHUNK_ROWS);
    u16 y = (u16)((band == 0 ? HOME_OV_BAND_Y0 : HOME_OV_BAND_Y1) + r);
    return (u32)y * row_bytes;
}

bool func_user_home_overlay_compose(void *frame, s16 page_offset)
{
    if (!home_ov_valid || frame == NULL) {
        return false;
    }
    const u32 row_bytes = GUI_SCREEN_WIDTH * sizeof(u16);
    const u32 chunk_bytes = (u32)HOME_OV_CHUNK_ROWS * row_bytes;
    u8 *dst_phys = (u8 *)((u32)frame & ~BIT(28));
    const u8 *base_phys = (const u8 *)((u32)home_ov_base & ~BIT(28));

    home_ov_init_frame(frame);

    // GPDMA0 是 GUI 的 DMA 通道, 双槽流水期间与 GUI 互斥
    os_mutex_gui_take();
    home_ov_dma0_t pending = {0};

    // 预取第 0 块背景
    home_ov_dma_copy(&home_ov_rows[0][0][0],
                     base_phys + home_ov_chunk_offset(0, row_bytes), chunk_bytes);

    for (u32 ci = 0; ci < HOME_OV_CHUNK_CNT; ci++) {
        u8 slot = (u8)(ci & 1U);
        u8 band = (u8)(ci / HOME_OV_CHUNKS_PER_BAND);
        u16 r = (u16)((ci % HOME_OV_CHUNKS_PER_BAND) * HOME_OV_CHUNK_ROWS);
        u32 off = home_ov_chunk_offset(ci, row_bytes);
        const u8 *base_ptr = base_phys + off;
        u8 *dst_ptr = dst_phys + off;
        u16 *cur = &home_ov_rows[slot][0][0];
        bool prefetched = false;

        if (home_ov_de_available) {
            home_ov_de_prepare_rows(page_offset, band, r, HOME_OV_CHUNK_ROWS);
            home_ov_de_job_t job;
            bool started = home_ov_de_start(&job, cur, cur,
                                            &home_ov_de_color[0][0], &home_ov_de_alpha[0][0],
                                            GUI_SCREEN_WIDTH, HOME_OV_CHUNK_ROWS);
            if (started) {
                // DE 运行期间: 等上一块写回完成, 并预取下一块背景
                home_ov_dma0_finish(&pending);
                if (ci + 1U < HOME_OV_CHUNK_CNT) {
                    home_ov_dma_copy(&home_ov_rows[slot ^ 1U][0][0],
                                     base_phys + home_ov_chunk_offset(ci + 1U, row_bytes),
                                     chunk_bytes);
                    prefetched = true;
                }
                u32 pend = home_ov_de_finish(&job, NULL);
                if (!(pend & HOME_OV_DE_DONE)) {
                    home_ov_de_available = false;
                    printf("[HOME_OV-DE] timeout pend=%08x, fallback CPU\n", pend);
                    home_ov_dma_copy(cur, base_ptr, chunk_bytes);
                    home_ov_cpu_rows(home_ov_rows[slot], page_offset, band, r, HOME_OV_CHUNK_ROWS);
                }
            } else {
                home_ov_de_available = false;
                printf("[HOME_OV-DE] start busy, fallback CPU\n");
                home_ov_cpu_rows(home_ov_rows[slot], page_offset, band, r, HOME_OV_CHUNK_ROWS);
            }
        } else {
            home_ov_cpu_rows(home_ov_rows[slot], page_offset, band, r, HOME_OV_CHUNK_ROWS);
        }

        if (!prefetched) {
            home_ov_dma0_finish(&pending);
            if (ci + 1U < HOME_OV_CHUNK_CNT) {
                home_ov_dma_copy(&home_ov_rows[slot ^ 1U][0][0],
                                 base_phys + home_ov_chunk_offset(ci + 1U, row_bytes),
                                 chunk_bytes);
            }
        }

        // 异步写回当前块到显示帧, 下一次迭代处理另一槽时再等待完成
        home_ov_dma0_start(&pending, dst_ptr, cur, chunk_bytes);
    }

    home_ov_dma0_finish(&pending);
    os_mutex_gui_release();
    return true;
}
#endif

//创建用户主页窗体：固定背景 + 4 页可滑动图标
compo_form_t *func_user_home_form_create(void)
{
    compo_form_t *frm = compo_form_create(true);

    //固定背景：挂在外层 page，不随 page_body 滑动
    compo_form_set_bg(frm, UI_BUF_BGIMG_BEACH_BIN);

    //4 页内容：横向排开放在 page_body 上，随翻页滚动
    for (u8 page = 0; page < HOME_PAGE_CNT; page++) {
        s16 cx = GUI_SCREEN_CENTER_X + page * GUI_SCREEN_WIDTH;

        for (u8 row = 0; row < 2; row++) {
            for (u8 col = 0; col < 2; col++) {
                u8 idx = row * 2 + col;
                compo_picturebox_t *icon = compo_picturebox_create(frm, home_page_icons[page][idx]);
                compo_picturebox_set_pos(icon,
                    cx + (col ? HOME_ICON_X_OFS : -HOME_ICON_X_OFS),
                    GUI_SCREEN_CENTER_Y + (row ? HOME_ICON_Y_OFS : -HOME_ICON_Y_OFS));
                home_icons[page][idx] = icon;
            }
        }
    }

    return frm;
}
