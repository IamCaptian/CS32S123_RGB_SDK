#include "include.h"
#include "func_user_home.h"
#include "api_gpdma.h"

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

// Each RGB565 row uses repeat or literal packets. The high bit marks a repeat.
static u16 avi_encode_row(const u16 *row, u16 *encoded)
{
    u16 used = 0;
    for (u16 x = 0; x < GUI_SCREEN_WIDTH;) {
        u16 start = x++;
        if (x < GUI_SCREEN_WIDTH && row[x] == row[start]) {
            do {
                x++;
            } while (x < GUI_SCREEN_WIDTH && row[x] == row[start]);
            if (encoded) {
                encoded[used] = AVI_RUN_REPEAT | (x - start);
                encoded[used + 1U] = row[start];
            }
            used += 2U;
        } else {
            while (x < GUI_SCREEN_WIDTH &&
                   (x + 1U == GUI_SCREEN_WIDTH || row[x] != row[x + 1U])) {
                x++;
            }
            u16 count = x - start;
            if (encoded) {
                encoded[used] = count;
                memcpy(encoded + used + 1U, row + start, count * sizeof(u16));
            }
            used += count + 1U;
        }
    }
    return used;
}

static void avi_decode_overlay_row(u16 *row, const u16 *encoded, const u16 *end)
{
    while (encoded != end) {
        u16 packet = *encoded++;
        u16 count = packet & ~AVI_RUN_REPEAT;
        if (packet & AVI_RUN_REPEAT) {
            u16 color = *encoded++;
            for (u16 i = 0; i < count; i++) {
                row[i] = color;
            }
        } else {
            memcpy(row, encoded, count * sizeof(u16));
            encoded += count;
        }
        row += count;
    }
}

void func_user_home_avi_overlay_release(void)
{
    if (avi_overlay_cache) {
        ab_free(avi_overlay_cache);
        avi_overlay_cache = NULL;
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

    tft_rgb_render_gui_to(overlay);
    dcache_invalidate_region(overlay, GUI_SCREEN_WIDTH * GUI_SCREEN_HEIGHT * sizeof(u16));

    widget_set_visible(frm->icon, true);

    avi_overlay = overlay;
    u32 cache_bytes = avi_cache_overlay(overlay);
    printf("[HOME_AVI] overlay rendered; SRAM cache=%u bytes\n", cache_bytes);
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

    const s16 card_top[2] = {
        GUI_SCREEN_CENTER_Y - BTN_GRID_Y_OFS - AVI_CARD_H / 2,
        GUI_SCREEN_CENTER_Y + BTN_GRID_Y_OFS - AVI_CARD_H / 2,
    };
    const s16 card_left[2] = {
        GUI_SCREEN_CENTER_X - BTN_GRID_X_OFS - AVI_CARD_W / 2,
        GUI_SCREEN_CENTER_X + BTN_GRID_X_OFS - AVI_CARD_W / 2,
    };
    const int off = page_offset % GUI_SCREEN_WIDTH;
    u16 staged_from = 0;
    u16 staged_until = 0;

    for (u16 row = 0; row < rows; row++, pixels += GUI_SCREEN_WIDTH) {
        int y = first_row + row;
        int band = -1;

        for (int i = 0; i < 2; i++) {
            if (y >= card_top[i] && y < card_top[i] + AVI_CARD_H) {
                band = i;
            }
        }

        bool navbar = y >= GUI_SCREEN_HEIGHT - NAVBAR_BAR_H;
        if (band < 0 && !navbar) {
            continue;
        }
        const u16 *ov_row;
        if (avi_overlay_cache) {
            avi_decode_overlay_row(avi_overlay_rows[0], avi_overlay_cache + avi_overlay_offsets[y],
                                   avi_overlay_cache + avi_overlay_offsets[y + 1U]);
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
            int icon_dy = y - (card_top[band] + AVI_CARD_H / 2);
            bool icon_row = icon_dy >= -AVI_ICON_H / 2 && icon_dy < AVI_ICON_H / 2;

            // Every page repeats the same card layout, so three page origins cover the wrap.
            for (int page = -1; page <= 1; page++) {
                int origin = page * GUI_SCREEN_WIDTH + off;
                for (int i = 0; i < 2; i++) {
                    int left = card_left[i] + origin;
                    int right = card_left[i] + origin + AVI_CARD_W;
                    if (left < 0) {
                        left = 0;
                    }
                    if (right > GUI_SCREEN_WIDTH) {
                        right = GUI_SCREEN_WIDTH;
                    }
                    if (left >= right) {
                        continue;
                    }

                    int icon_l = card_left[i] + origin + AVI_CARD_W / 2 - AVI_ICON_W / 2;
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
