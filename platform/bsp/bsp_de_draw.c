/**
 * @file    bsp_de_draw.c
 * @brief   无 GUI 版的「图片直绘」：DE 旋转缩放 + alpha 混叠 + PSRAM 分块合成 + 推屏
 * @details 给不跑芯海 GUI 的方案提供一条完整画图链路：把 ARGB8888 源图按矩阵旋转缩放、
 *          与背景色混叠成 RGB565，再整块或逐行推到屏上。多张图可以先合成到一块 PSRAM 画布
 *          （dsp_canvas_* 系列）最后一次性推屏，这样重叠的图才有真正的混叠效果。
 *          对外的三种接法：单图直推 dsp_draw_pic / dsp_draw_pic_x、只取缓冲
 *          dsp_draw_pic_to_buf、多图合成 dsp_canvas_begin → draw → flush。
 * @note    **硬件约束决定了一切设计**：DE 的地址寄存器和 SPI 的 DMA 只能访问 SRAM，
 *          所以源块和输出块都必须先经 SRAM 暂存；PSRAM 只出现在 CPU / GPDMA1 参与的环节
 *          （画布、显存）。GUI 模式下画布反而可以留在 PSRAM，因为由 GUI 的图像加载器搬。
 * @note    一帧的完整数据流、每种屏型的推屏路径、GPDMA 分块策略，以及踩过的
 *          「ERR 80 / halt 8001」死机坑，都写在下面紧接着的那段整块说明里——
 *          改这块代码之前先读它一遍，能省掉一次烧板。
 * @note    整个文件包在 GUI_USE_DE_API 里，关掉时本文件不产生任何代码。
 */
#include "include.h"
#include "bsp_de_draw.h"

#if GUI_USE_DE_API
#include "bsp_mem/tlsf.h"

#if GUI_ENGINE_EN
#include "compo_picturebox.h"   //GUI 模式：画布交给图像框推屏
#endif

#define TRACE_EN                1       // 1 = 打开直绘模块的调试打印（量产可关）

#if TRACE_EN
#define TRACE(...)              printf(__VA_ARGS__)     // 打开时的实现
#else
#define TRACE(...)              // 关掉时展开成空，不产生代码
#endif

/*============================================================================
 * bsp_de_draw.c -- 无 GUI 版图片直绘实现（PSRAM 分块渲染）
 *
 * 硬件约束（决定了下面所有设计）：
 *   - DE 的地址寄存器、SPI 的 DMA 都**只能访问 SRAM**；
 *   - 本模块的 DE/SPI 操作不接受 PSRAM，源块和输出块都先通过 SRAM 暂存。
 *   - GUI 的 GPU 图像加载器可以读取 PSRAM 并搬入其工作缓存；
 *     因此发布给 compo_picturebox_set_ram() 的完整 PSRAM 画布是合法的。
 *   - GUI_ENGINE_EN=1 时，调用方须以 os_mutex_gui_take()/release() 包住整帧，
 *     防 CPU 和 GPU 同时改 DE 寄存器/清 DEPEND；nogui 不需要这组帧锁。
 *
 * 内存分工：
 *   PSRAM（.dsp.buf 段，TLSF 管理，默认 256KB）
 *     - 源图 demo_src[]（客户可放任意大图）
 *     - 合成画布 dsp_canvas（RGB565，demo 用 200x200）
 *   SRAM（编译期静态数组，DE/SPI 唯一能碰的地方）
 *     - dsp_big_src    104x104x4  源图分块暂存
 *     - dsp_out_argb   out x out x4  DE 旋转缩放输出
 *     - dsp_out_rgb    out x out x2  混叠输出
 *     - dsp_big_stage  96x96x2     画布分块读改写暂存
 *     - dsp_line       GUI_SCREEN_WIDTH x2  推屏行缓冲（跟屏幕宽走）
 *
 * 一帧的完整流程（4 张图重叠混叠）：
 *   1) dsp_canvas_clear()  用 GPDMA1 2D 搬运把 PSRAM 画布铺成背景色
 *      （SRAM dsp_fill_chunk 背景色块按 8 行一块，逐块铺）
 *   2) 逐张 dsp_canvas_draw() -> dsp_canvas_draw_big()
 *      2.1 算渲染尺寸 dw x dh = 源尺寸 x zoom
 *      2.2 建"目标->源"矩阵（DE 的横纵步进约定，见 dsp_mat_rotate_scale）
 *      2.3 用矩阵反求整张图在屏幕上的 AABB，再裁到画布
 *      2.4 按 <=64 的目标块循环，每块走 dsp_canvas_tile()：
 *          a. 块四角反算源 AABB（带采样余量），超出 104 就二分目标块重试
 *          b. 源 AABB 搬到 SRAM dsp_big_src（PSRAM 源图走 GPDMA1 2D / CPU；
 *             flash 源走 os_spiflash_read 按行读）
 *          c. 矩阵减掉源 AABB 原点
 *          d. dsp_sr_sram()：先清 SRAM 输出块，再 de_sr() 旋转缩放
 *          e. 画布对应块 PSRAM -> SRAM dsp_big_stage（GPDMA1 2D / CPU）
 *          f. dsp_blend_sram()：gpu_de_line_blend() 做 alpha/混叠
 *          g. SRAM 暂存写回 PSRAM 画布（GPDMA1 2D / CPU）
 *   3) dsp_canvas_flush() -> dsp_flush_default()
 *      逐行 GPDMA1 memcpy 把 PSRAM 画布拷到 SRAM dsp_line，
 *      再 lcd_push_line_nogui() 推屏（按屏型见下面数据流图 ③）
 *
 * 输出框尺寸规则：
 *   - SRAM 模式下 out = 1.4142 x 最大渲染边长 + 4，按 8 对齐，上限 DSP_OUT_LIMIT；
 *   - PSRAM 模式下 out 固定 64（只做 DE 工作块），渲染多大由分块数量决定；
 *   - 框在 dsp_config() 时算一次，之后固定不变，图心不会抖。
 *
 * 数据流图（flash -> SRAM -> PSRAM -> SRAM -> LCD 的完整搬运关系）
 *
 *   ① 帧首清底 dsp_canvas_clear()：
 *
 *      SRAM dsp_fill_chunk（8 行背景色块）
 *              │ GPDMA1 2D（8 行一块，逐块铺）
 *              ▼
 *      PSRAM 画布
 *
 *   ② 逐图分块渲染 dsp_canvas_tile()（每块 <=64x64，源块 <=104x104）：
 *
 *      ┌─ 模式 0：PSRAM 源图 ──GPDMA1 2D 拷贝──┐
 *      │  （DSP_GPDMA_EN=0 时退回 CPU 按行 memcpy） │
 *      └─ 模式 1：flash ──os_spiflash_read 按行──┴─> SRAM dsp_big_src
 *       （DEMO_SRC_FROM_FLASH=1，当前默认，不占 PSRAM）
 *
 *      SRAM dsp_big_src ──DE 旋转缩放──> SRAM dsp_out_argb（ARGB8888）
 *
 *      PSRAM 画布 ──GPDMA1 2D 拷贝──> SRAM dsp_big_stage（读改写）
 *                                          │
 *                                          │ dsp_blend_sram() 混叠
 *                                          ▼
 *      SRAM dsp_big_stage（RGB565）──GPDMA1 2D 拷贝──> PSRAM 画布
 *
 *      注：② 段三处 PSRAM<->SRAM 搬运（源块、画布读、画布写）
 *          统一由 DSP_GPDMA_EN 开关切换 GPDMA1 2D 拷贝 / CPU 按行 memcpy。
 *
 *   ③ 帧尾推屏 dsp_canvas_flush()（逐行）：
 *
 *      PSRAM 画布 ──GPDMA1 memcpy──> SRAM dsp_line（行缓冲）
 *
 *      之后 lcd_push_line_nogui() 按屏型分两条路：
 *
 *      a) 显存屏（PRGB16 / SRGB8 / QSPI RAMLESS，如 800x480 ST7265）：
 *         dsp_line ──CPU 逐 u16 写──> PSRAM 显存 ──LCD 控制器连续扫描──> LCD
 *         （显存禁 burst/宽字写，只能逐 16 位单拍，这是此类屏的硬瓶颈）
 *
 *      b) 带 GRAM 屏（QSPI，如 320x385 ST77916）：
 *         dsp_line ──LCD 控制器 QSPI DMA──> LCD GRAM
 *         （SPI2 屏同理走 SPI2 DMA）
 *
 *   规律：凡是 DE 的箭头，两端都必须是 SRAM（DE 只能访问 SRAM）；
 *         PSRAM 只出现在 CPU / GPDMA1 参与的那几段（画布、显存）；
 *         GPDMA1 2D / memcpy 搬运两端也必须经 SRAM 或非 cache 地址。
 *
 *   两种模式的区别只在"源块怎么来"：
 *     模式 0 每帧做 PSRAM -> SRAM 的拷贝（GPDMA1 2D 或 CPU），快，但源图常驻 PSRAM；
 *     模式 1 每个分块从 flash 重读一次（os_spiflash_read 按行），省掉源图常驻
 *            （等于全部源图字节数），帧率会低一些。画布本身两种模式都在 PSRAM。
 *
 *   这条链路要求 PSRAM 必须存在：画布在 PSRAM 池里。
 *   没有 PSRAM（DEMO_PSRAM_EN = 0）时 demo 不运行，不会改成全程 SRAM。
 *
 *==========================================================================*/

//平台内部接口（libplatform.a 导出，api_de.h 未暴露矩阵版）
void de_sr(void *dst, const void *src, u16 sw, u16 sh, u16 dw, u16 dh,
           int32_t src_stride, int32_t dst_stride, int32_t m[3][3], u8 mode);

static u8 *dsp_out_argb;                    //DE 输出（ARGB8888）
static u8 *dsp_out_rgb;                     //混叠输出（RGB565）
static u16 dsp_out_size;                    //当前输出框边长（0 = 未配置）
static u16 dsp_src_w_max;                   //当前支持的源图最大宽
static u16 dsp_src_h_max;                   //当前支持的源图最大高
/* 默认留在普通 SRAM；工程可用 DSP_BUF_ATTR 把它们搬到别处
 * (standard 工程 SRAM 余量不足，搬进 gpu_ram: 0x60000~0x90000，仍在 DE/GPDMA 可访问范围内) */
#ifndef DSP_BUF_ATTR
#define DSP_BUF_ATTR            __attribute__((aligned(8)))
#endif

#if !GUI_ENGINE_EN
static u16 dsp_line[GUI_SCREEN_WIDTH] DSP_BUF_ATTR;   //直推行缓冲（4 字节对齐，推屏的 GPDMA 直接搬这一行）
#endif

/* 直推屏原语：由接入方的推屏适配层实现，只有 dsp_canvas_flush() 会用到 */
void lcd_window_nogui(u16 x0, u16 y0, u16 x1, u16 y1);
void lcd_push_start_nogui(void);
void lcd_push_line_nogui(void *buf, u16 w);
void lcd_push_end_nogui(void);
static u16 dsp_bg = DSP_DEFAULT_BG;
static bool dsp_ready;

/* 画布铺底用 GPDMA 分块刷（2D->PSRAM）。
 * 历史：之前 3 种 clear-DMA 写法都会在几十秒内 "ERR 80 / halt 8001"，当时误以为是
 * 它和 LCD 扫描抢 PSRAM；二分定位后真凶是 lcd_fb_write_line_nogui 的 u32 打包写显存
 * （显存被宽字写打死后 LCD 控制器挂掉）。显存改回逐 u16 写后重新打开这里验证。 */
#ifndef DSP_CLEAR_DMA_EN
#define DSP_CLEAR_DMA_EN        1
#endif

#if DSP_CLEAR_DMA_EN
#ifndef DSP_CLEAR_ROWS
#define DSP_CLEAR_ROWS          8
#endif
static u16 dsp_fill_chunk[GUI_SCREEN_WIDTH * DSP_CLEAR_ROWS] DSP_BUF_ATTR;  //铺底用的 8 行背景色（GPDMA 分块源）
#endif


//Local signed floor division, independent of the platform 64-bit divide helper.
//The determinant is Q32 and can lie between INT32_MAX and UINT32_MAX.
/**
 * @brief  有符号向下取整除法（num / den，朝 -∞ 取整）
 * @note   平台只给无符号除法助手，而这里要算的是 DE 矩阵行列式（Q32，可能落在
 *         INT32_MAX~UINT32_MAX 之间），所以自己用 64 位长除法实现，并保证负数方向一致
 */
static s32 dsp_floor_ratio(s64 num, s64 den)
{
    bool negative = num < 0;
    uint64_t value = negative ? (uint64_t)(-(num + 1)) + 1u : (uint64_t)num;
    uint64_t divisor = (uint64_t)den;
    uint64_t quotient = 0, remainder = 0;
    for (s32 bit = 63; bit >= 0; bit--) {
        remainder = (remainder << 1) | ((value >> bit) & 1u);
        if (remainder >= divisor) {
            remainder -= divisor;
            quotient |= (uint64_t)1 << bit;
        }
    }
    if (quotient > 2147483647u) return negative ? -2147483647 : 2147483647;
    return negative ? -(s32)quotient - (remainder != 0) : (s32)quotient;
}

/* 分块渲染 / PSRAM 画布暂存用的 SRAM 缓冲（DE 与 SPI 都只能碰 SRAM） */
/*============================================================================
 * GUI 模式下的 RAM 图像头（8 字节）
 *
 * 芯海 GUI 的 compo_picturebox_set_ram() 靠这 8 字节认图；
 * gui_set_ram_check() 反汇编可见校验"前 4 字节 == 0x00024150"，即：
 *   [0]='P'  [1]='A'  [2..3]=u16 格式  [4..5]=u16 宽  [6..7]=u16 高
 * 0x0002 = RGB565（截图缓存 cur_scbuf 用的就是它）。
 *========================================================================*/
#if GUI_ENGINE_EN
#define DSP_IMG_HDR_SIZE        8
#define DSP_IMG_FMT_RGB565      0x0002
#endif

#ifndef DSP_SRC_TILE
#define DSP_SRC_TILE    48         //单块源 AABB 上限
#endif
#ifndef DSP_TILE_MAX
#define DSP_TILE_MAX    72          //分块边长上限（越小越省 SRAM，块数越多）
#endif

static u8 dsp_big_src[DSP_SRC_TILE * DSP_SRC_TILE * 4] DSP_BUF_ATTR;
static u16 dsp_big_stage[DSP_TILE_MAX * DSP_TILE_MAX] DSP_BUF_ATTR;

/*---------------------------------------------------------------------------
 * PSRAM <-> SRAM 搬运方式 + 分块渲染耗时拆解
 *
 * 分块渲染每块要在 PSRAM 和 SRAM 之间搬三次：
 *   ① 源图块   PSRAM(ref) -> SRAM dsp_big_src     （flash 源走 os_spiflash_read，不受此开关影响）
 *   ② 画布读   PSRAM 画布  -> SRAM dsp_big_stage   （DE 只能访问 SRAM）
 *   ③ 画布写   SRAM dsp_big_stage -> PSRAM 画布
 * ②③ 是纯粹的整块搬移，用 GPDMA1 的 2D 拷贝一次做完（CPU 只等），比逐行 memcpy 省时间。
 * 画布和 stage 的行跨都是整像素，正好是 2D 拷贝适用的场景。
 *-------------------------------------------------------------------------*/
#ifndef DSP_GPDMA_EN
#define DSP_GPDMA_EN            1       //1=PSRAM 搬运走 GPDMA1  0=CPU memcpy（对比用）
#endif

#ifndef DSP_PROFILE_EN
#define DSP_PROFILE_EN          1       //1=统计分块渲染各段耗时（dsp_prof_dump 打印）
#endif

static bool dsp_dma_copy_en = (DSP_GPDMA_EN != 0);

void dsp_set_dma_copy_en(bool en)
{
    dsp_dma_copy_en = en;
}

#if DSP_PROFILE_EN
static u32 dsp_prof_src;        //① 源图块搬运
static u32 dsp_prof_rd;         //② 画布读
static u32 dsp_prof_wr;         //③ 画布写
static u32 dsp_prof_de;         //DE 渲染 + 混叠
static u32 dsp_prof_tiles;      //块数

/* 分块渲染的耗时拆解：T0 记下起点，ADD 把「上一段到现在的耗时」累加进统计量并重设起点。
 * 典型用法是「搬源块 / DE / 搬画布」三段各夹一个 ADD，dsp_prof_dump() 打平均值。 */
#define DSP_PROF_T0()           u32 _t0 = tick_get()
#define DSP_PROF_ADD(v)         do { (v) += tick_get() - _t0; _t0 = tick_get(); } while (0)

void dsp_prof_dump(u32 frames)
{
    if ((frames == 0) || (dsp_prof_tiles == 0)) {
        printf("dsp prof: no tile in this window\n");
        dsp_prof_src = dsp_prof_rd = dsp_prof_wr = dsp_prof_de = dsp_prof_tiles = 0;
        return;
    }
    printf("dsp prof: %u tiles/%u frames, per frame: src[%d.%dms] rd[%d.%d] wr[%d.%d] de[%d.%d]\n",
           (unsigned)dsp_prof_tiles, (unsigned)frames,
           (int)(dsp_prof_src * 10u / frames / 10), (int)(dsp_prof_src * 10u / frames % 10),
           (int)(dsp_prof_rd * 10u / frames / 10), (int)(dsp_prof_rd * 10u / frames % 10),
           (int)(dsp_prof_wr * 10u / frames / 10), (int)(dsp_prof_wr * 10u / frames % 10),
           (int)(dsp_prof_de * 10u / frames / 10), (int)(dsp_prof_de * 10u / frames % 10));
    dsp_prof_src = dsp_prof_rd = dsp_prof_wr = dsp_prof_de = dsp_prof_tiles = 0;
}
#else
void dsp_prof_dump(u32 frames)
{
    (void)frames;
}
#endif


//把源图的一行搬到 SRAM 源块。
//flash 资源不能用普通指针读（会取到无效数据），必须走 os_spiflash_read；
//它的目标也必须是 SRAM，dsp_big_src 正好满足。
/**
 * @brief  把源图的一行搬进 SRAM 源块（按来源是 flash 还是普通内存分两条路）
 * @note   flash 资源不能用普通指针读（取到的是无效数据），必须走 os_spiflash_read，
 *         而且它的目标地址也必须是 SRAM——dsp_big_src 正好满足
 */
static void dsp_src_row_copy(u8 *dst, const void *src, u32 bytes, bool flash)
{
    if (flash) {
        os_spiflash_read(dst, (u32)src, bytes);
    } else {
        memcpy(dst, src, bytes);
    }
}


/*============================================================================
 * DE 渲染缓冲的内存来源：SRAM 用户堆 或 PSRAM（TLSF 管理）
 *
 * PSRAM 池是一块静态缓冲，放在链接脚本的 .psram_nocache_bss 段（匹配 .dsp.buf*），
 * 仅供 CPU 存储源图和画布；禁止把 PSRAM 指针传给 DE/SPI。
 * TLSF 支持独立 malloc/free；DE 工作块始终来自 SRAM。
 *
 * PSRAM 依赖（DSP_PSRAM_EN 跟随 NOC_PSRAM_EN）：
 *   - = 0 时池子根本不编译，dsp_set_mem_mode(DSP_MEM_PSRAM) 被拒绝，
 *     画布接口一律返回失败；不会退化成"用 SRAM 假装是 PSRAM"。
 *   - 画布本身也要求 PSRAM 模式，SRAM 模式下 dsp_canvas_begin() 直接失败。
 *==========================================================================*/
#ifndef DSP_PSRAM_POOL_SIZE
#define DSP_PSRAM_POOL_SIZE     (256 * 1024UL)
#endif

#ifndef DSP_PSRAM_EN
#define DSP_PSRAM_EN            (1 * NOC_PSRAM_EN)
#endif

#if DSP_PSRAM_EN
static u8 dsp_psram_pool[DSP_PSRAM_POOL_SIZE] __attribute__((section(".dsp.buf"), aligned(8)));
static tlsf_t dsp_psram_tlsf;
#endif

static dsp_mem_mode_t dsp_mem_mode = DSP_MEM_SRAM;

void dsp_set_mem_mode(dsp_mem_mode_t mode)
{
    if (mode != DSP_MEM_SRAM && mode != DSP_MEM_PSRAM) {
        return;
    }

#if !DSP_PSRAM_EN
    if (mode == DSP_MEM_PSRAM) {
        TRACE("dsp: PSRAM not available (NOC_PSRAM_EN=0), stay SRAM\n");
        return;                                 //保持 SRAM，不假装成功
    }
#endif

    dsp_mem_mode = mode;
}

dsp_mem_mode_t dsp_get_mem_mode(void)
{
    return dsp_mem_mode;
}

//惰性初始化 PSRAM 的 TLSF 堆（第一次用到才建，SRAM 模式完全不碰 PSRAM）
/**
 * @brief  惰性初始化 PSRAM 上的 TLSF 堆（第一次要用 PSRAM 时才建）
 * @return true = 堆可用；false = 没有 PSRAM（DSP_PSRAM_EN=0）或建堆失败
 * @note   SRAM 模式完全不会碰到 PSRAM，所以这个初始化是「用到才做」
 * @note   池子是一块静态缓冲，放在 .dsp.buf 段（链接脚本的 .psram_nocache_bss），
 *         仅供 CPU 存源图和画布——禁止把这里分配的指针交给 DE/SPI
 */
static bool dsp_psram_heap_init(void)
{
#if !DSP_PSRAM_EN
    return false;                               //没有 PSRAM，任何 PSRAM 分配都失败
#else
    if (dsp_psram_tlsf == NULL) {
        dsp_psram_tlsf = tlsf_create_with_pool(dsp_psram_pool, DSP_PSRAM_POOL_SIZE);

        if (dsp_psram_tlsf == NULL) {
            TRACE("dsp psram: tlsf create fail\n");
            return false;
        }

    }

    return true;
#endif
}

//按选定模式分配，不隐式回退到另一堆。
/**
 * @brief  按当前内存模式分配一块缓冲，并把内容清 0
 * @return 缓冲区指针；模式不支持、没有 PSRAM 或内存不够时返回 NULL
 * @note   严格按模式走，**不隐式回退到另一块堆**：PSRAM 模式下失败就是失败，
 *         免得客户以为拿到了 PSRAM 结果其实在 SRAM 里
 * @note   PSRAM 分支按 8 字节对齐分配（DE 与 GPDMA 都要求对齐）
 */
static void *dsp_mem_alloc(u32 size)
{
    if (size == 0) {
        return NULL;
    }

    if (dsp_mem_mode == DSP_MEM_PSRAM) {
#if !DSP_PSRAM_EN
        return NULL;                            //没有 PSRAM，PSRAM 分配一律失败
#else
        if (!dsp_psram_heap_init()) {
            return NULL;
        }

        void *ptr = tlsf_memalign(dsp_psram_tlsf, 8, size);

        if (ptr == NULL) {
            TRACE("dsp psram: no memory for %u B\n", (unsigned)size);
        } else {
            memset(ptr, 0, size);
        }

        return ptr;
#endif
    }

    return ab_zalloc(size);
}

//按指针所属堆释放，不依赖当前模式（切换模式不会把旧指针交错堆）。
/**
 * @brief  按指针所属的堆释放（不看当前内存模式）
 * @note   先判断地址是否落在 PSRAM 池范围内，是就交给 TLSF，否则交回 SRAM 用户堆；
 *         这样中途 dsp_set_mem_mode() 切过模式也不会把旧指针还错堆
 */
static void dsp_mem_free(void *ptr)
{
    if (ptr == NULL) {
        return;
    }

#if DSP_PSRAM_EN
    u32 addr = (u32)ptr;

    if (addr >= (u32)dsp_psram_pool &&
        addr - (u32)dsp_psram_pool < DSP_PSRAM_POOL_SIZE) {
        if (dsp_psram_tlsf) {
            tlsf_free(dsp_psram_tlsf, ptr);
        }

        return;
    }
#endif

    ab_free(ptr);
}

//只允许本工程 SRAM 工作区；覆盖 .bss、线程栈、awake/retained/disp 堆。
/**
 * @brief  判断一段地址是不是落在本工程可用的 SRAM 工作区里
 * @return true = 在 [0x20400, 0x90000) 内且长度不越界；false = 不是
 * @note   这是「能不能交给 DE/SPI」的唯一判据：覆盖 .bss、线程栈、awake/retained/disp
 *         各段堆，也覆盖 standard 工程把缓冲搬到的 gpu_ram（0x60000~0x90000）
 * @note   PSRAM 与 flash 地址在这里一定会被判 false，这正是我们要的拦截
 */
static bool dsp_sram_range(const void *ptr, u32 bytes)
{
    u32 addr = (u32)ptr;
    return bytes != 0 && addr >= 0x20400u && addr < 0x90000u &&
           bytes <= 0x90000u - addr;
}

//所有 DE SR 调用都经过这个入口；绝不尝试用硬件读 PSRAM/Flash。
/**
 * @brief  DE 旋转缩放的唯一入口（保证源与目标都在 SRAM 里）
 * @return true = 已渲染；false = 参数非法或地址不在 SRAM，已被拦下
 * @note   先做完整的参数与地址检查，然后**逐行清空目标块**再调 de_sr()：
 *         这块工作区是跨图层、跨 tile 复用的，被硬件裁掉的像素不能留着上层的 alpha
 * @note   矩阵先拷到 SRAM 栈上再给硬件，所以调用者可以传 flash 里的常量矩阵
 * @note   绝不做「用硬件直接读 PSRAM/flash」的尝试，那条路是死路
 */
static bool dsp_sr_sram(void *dst, const void *src, u16 sw, u16 sh,
                        u16 dw, u16 dh, s32 ss, s32 ds, s32 m[3][3])
{
    if (!sw || !sh || !dw || !dh || ss < (s32)sw * 4 || ds < (s32)dw * 4 ||
        !dsp_sram_range(src, (u32)(sh - 1) * ss + (u32)sw * 4) ||
        !dsp_sram_range(dst, (u32)(dh - 1) * ds + (u32)dw * 4) || m == NULL) {
        TRACE("dsp: reject DE SR src:%x dst:%x %ux%u -> %ux%u\n",
              (u32)src, (u32)dst, sw, sh, dw, dh);
        return false;
    }
    //矩阵由 CPU 读寄存器，允许调用者使用 Flash 常量；工作副本仍在 SRAM 栈。
    s32 hw_m[3][3];
    memcpy(hw_m, m, sizeof(hw_m));
    //The workspace is reused across layers/tiles. Clear every requested row:
    //a hardware-clipped pixel must never reuse the previous layer's alpha.
    for (u16 row = 0; row < dh; row++) {
        memset((u8 *)dst + (u32)row * ds, 0, (u32)dw * 4);
    }
    DEARGB = 0xffffffff;
    de_sr(dst, src, sw, sh, dw, dh, ss, ds, hw_m, GPU_SR_ARGB_TO_ARGB);
    return true;
}

/**
 * @brief  把 DE 输出的 ARGB 前景块混叠到 RGB565 背景块上
 * @return true = 混叠完成；false = 尺寸或地址不合法，已被拦下
 * @note   走 gpu_de_line_blend() 的 ARGB->RGB565 抗锯齿通道；alpha 与 blend 直接透传给硬件
 * @note   只做混叠，不清底——清底与铺背景色由调用者在外面做（直绘模式铺 dsp_bg，
 *         画布模式铺 dsp_canvas_bg）
 */
static bool dsp_blend_sram(void *bg, void *fg, u16 w, u16 h,
                           s32 ss, s32 ds, u8 alpha, u8 blend)
{
    if (!w || !h || ss < (s32)w * 4 || ds < (s32)w * 2 ||
        !dsp_sram_range(fg, (u32)(h - 1) * ss + (u32)w * 4) ||
        !dsp_sram_range(bg, (u32)(h - 1) * ds + (u32)w * 2)) {
        TRACE("dsp: reject DE blend fg:%x bg:%x %ux%u\n",
              (u32)fg, (u32)bg, w, h);
        return false;
    }
    gpu_de_line_blend(bg, fg, NULL, w, h, ss, ds, 0, alpha,
                      GPU_BLEND_ARGB_TO_RGB_AA, blend);
    return true;
}

//公开版：客户存大图/中间结果用
void *dsp_malloc(u32 size)
{
    return dsp_mem_alloc(size);
}

void dsp_mfree(void *ptr)
{
    dsp_mem_free(ptr);
}

void dsp_set_bg(u16 rgb565)
{
    dsp_bg = rgb565;
}

//放大到 DSP_OUT_ALIGN 的整数倍
u16 dsp_align_up(u16 v)
{
    return (u16)((v + DSP_OUT_ALIGN - 1) / DSP_OUT_ALIGN * DSP_OUT_ALIGN);
}

bool dsp_begin(void)
{
    if (dsp_ready) {
        return true;
    }

    dsp_ready = true;
    return true;
}

void dsp_end(void)
{
    if (dsp_out_argb) {
        ab_free(dsp_out_argb);
        dsp_out_argb = NULL;
    }

    if (dsp_out_rgb) {
        ab_free(dsp_out_rgb);
        dsp_out_rgb = NULL;
    }

    dsp_out_size = 0;
    dsp_ready = false;
}

/* 按"源图最大尺寸 + 最大缩放"配置输出框
 *   渲染边长 = src * zoom；外接框 = 1.4142 * 渲染边长 + 4
 *
 * 内存不足时**自动降低缩放**重试（最低 1.0 倍），所以客户改源图宽高也能直接跑起来：
 * 实际可用的最大渲染边长通过 dsp_get_info() 的 max_draw 反映。
 */
bool dsp_config(u16 max_src_w, u16 max_src_h, u16 max_zoom_q8)
{
    if (max_src_w == 0 || max_src_h == 0) {
        return false;
    }

    if (dsp_mem_mode == DSP_MEM_SRAM && max_src_w > DSP_MAX_SRC_W) {
        max_src_w = DSP_MAX_SRC_W;
    }

    if (dsp_mem_mode == DSP_MEM_SRAM && max_src_h > DSP_MAX_SRC_H) {
        max_src_h = DSP_MAX_SRC_H;
    }

    if (max_zoom_q8 < 32) {
        max_zoom_q8 = 32;                   //最小 0.125 倍，避免除零
    }

    u16 eff_zoom = max_zoom_q8;

    for (;;) {
        u32 dw = ((u32)max_src_w * eff_zoom) >> 8;
        u32 dh = ((u32)max_src_h * eff_zoom) >> 8;
        u32 side = (dw > dh) ? dw : dh;

        u16 need = (u16)((((side * 1448) >> 10) + 4 + DSP_OUT_ALIGN - 1) / DSP_OUT_ALIGN * DSP_OUT_ALIGN);

        if (dsp_mem_mode == DSP_MEM_PSRAM) {
            need = 64;              //固定 SRAM 工作块，与源图/结果尺寸无关
        }

        if (need > DSP_OUT_LIMIT) {
            need = DSP_OUT_LIMIT;
        }

        //尺寸没变：只更新源图上限，不重新分配
        if (need <= dsp_out_size && dsp_out_argb && dsp_out_rgb) {
            dsp_src_w_max = max_src_w;
            dsp_src_h_max = max_src_h;
            return true;
        }

        u8 *nargb = ab_zalloc((u32)need * need * 4);   //DE 只能访问 SRAM，必须固定 SRAM
        u8 *nrgb  = ab_zalloc((u32)need * need * 2);

        if (nargb && nrgb) {
            //先分配成功再释放旧的，避免中途失败把屏搞黑
            if (dsp_out_argb) {
                ab_free(dsp_out_argb);
            }

            if (dsp_out_rgb) {
                ab_free(dsp_out_rgb);
            }

            dsp_out_argb = nargb;
            dsp_out_rgb = nrgb;
            dsp_out_size = need;
            dsp_src_w_max = max_src_w;
            dsp_src_h_max = max_src_h;

            return true;
        }

        if (nargb) {
            ab_free(nargb);
        }

        if (nrgb) {
            ab_free(nrgb);
        }

        //内存不够：降一档缩放重试；已经到 1.0 倍还不行就彻底失败
        if (eff_zoom <= 256) {
            TRACE("dsp config: no mem, %dx%d @1.0x needs %d B\n",
                  max_src_w, max_src_h, need * need * 6);
            return false;
        }

        eff_zoom -= 8;

        if (eff_zoom < 256) {
            eff_zoom = 256;
        }
    }
}

void dsp_clear(u16 rgb565)
{
    dsp_fill_rect(0, 0, GUI_SCREEN_WIDTH, GUI_SCREEN_HEIGHT, rgb565);
}

void dsp_fill_rect(s16 x, s16 y, u16 w, u16 h, u16 rgb565)
{
#if GUI_ENGINE_EN
    //GUI 模式下屏幕由 GUI 绘制，这里不做直写
    (void)x; (void)y; (void)w; (void)h; (void)rgb565;
    return;
#else
    if (w == 0 || h == 0 || w > GUI_SCREEN_WIDTH) {
        return;
    }

    //显示事务与GUI推屏一样申请192M；nogui没有GUI线程占用该显示时钟槽。
    //使用req/free而不是永久sys_clk_set，不改变蓝牙等其它任务的时钟申请。
    if (!sys_clk_req(INDEX_GUI, SYS_192M)) {
        TRACE("dsp: LCD clock request failed\n");
        return;
    }
    for (u16 i = 0; i < w; i++) {
        dsp_line[i] = rgb565;
    }

    lcd_window_nogui((u16)x, (u16)y, (u16)(x + w - 1), (u16)(y + h - 1));
    lcd_push_start_nogui();

    for (u16 i = 0; i < h; i++) {
        lcd_push_line_nogui(dsp_line, w);
    }

    lcd_push_end_nogui();
    sys_clk_free(INDEX_GUI);
#endif // GUI_ENGINE_EN
}

/*
 * 逆映射（dest->src）：p = R(-θ)·(q - c_q)/zoom + c_s
 *   c_q = 输出框中心 (cw/2, ch/2)
 *   DEPAR6 HDR_X_STEP  = d(src_x)/d(out_x) =  cos·sw/dw
 *   DEPAR7 HDR_Y_STEP  = d(src_y)/d(out_x) = -sin·sw/dw
 *   DEPAR8 VDIR_X_STEP = d(src_x)/d(out_y) =  sin·sh/dh
 *   DEPAR9 VDIR_Y_STEP = d(src_y)/d(out_y) =  cos·sh/dh
 *   POS = c_s - R(-θ)·(c_q/zoom)
 * 全部四舍五入，避免逐帧截断误差导致图像中心摆动。
 */
void dsp_mat_rotate_scale(s32 m[3][3], s16 angle, s16 sw, s16 sh, s16 dw, s16 dh,
                          s16 cw, s16 ch)
{
    if (sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || cw <= 0 || ch <= 0) {
        dsp_mat_identity(m);
        return;
    }

    s32 cos_a = COS(angle);                         //Q16
    s32 sin_a = SIN(angle);
    s32 half_sw = (s32)(sw / 2) << 16;
    s32 half_sh = (s32)(sh / 2) << 16;
    s32 half_cw = (s32)(cw / 2) << 16;
    s32 half_ch = (s32)(ch / 2) << 16;

    m[0][0] = (s32)((((s64)cos_a * sw) + (dw / 2)) / dw);
    m[0][1] = (s32)(((-(s64)sin_a * sw) + (dw / 2)) / dw);
    m[1][0] = (s32)((((s64)sin_a * sh) + (dh / 2)) / dh);
    m[1][1] = (s32)((((s64)cos_a * sh) + (dh / 2)) / dh);

    s32 px = muls_shift16(cos_a, half_cw) + muls_shift16(sin_a, half_ch);
    s32 py = muls_shift16(-sin_a, half_cw) + muls_shift16(cos_a, half_ch);

    m[0][2] = half_sw - (s32)(((s64)px * sw) / dw) - 0x8000;
    m[1][2] = half_sh - (s32)(((s64)py * sh) / dh) - 0x8000;

    m[2][0] = 0;
    m[2][1] = 0;
    m[2][2] = 1;
}

void dsp_mat_identity(s32 m[3][3])
{
    m[0][0] = 1 << 16;
    m[0][1] = 0;
    m[0][2] = -0x8000;

    m[1][0] = 0;
    m[1][1] = 1 << 16;
    m[1][2] = -0x8000;

    m[2][0] = 0;
    m[2][1] = 0;
    m[2][2] = 1;
}

/*============================================================================
 * 渲染核心：只做"旋转缩放 + 铺底 + 混叠"，不推屏
 *   返回混合好的 RGB565 缓冲和几何信息，交给上层的推屏方式决定怎么显示
 *==========================================================================*/
/**
 * @brief  渲染核心：只做「旋转缩放 + 铺底 + 混叠」，不推屏
 * @return true = 渲染完成并回填 buf/w/h/ox/oy；false = 未配置、参数非法或地址被拦
 * @note   输出的是输出框大小的 RGB565 缓冲，几何信息（左上角 ox/oy）一并回填，
 *         具体怎么显示交给上层——这是直推、只取缓冲、合成画布三条路共用的核心
 * @note   源图不在 SRAM 时（PSRAM 或 flash）会先按行搬进 dsp_big_src，
 *         但只有单边不超过 DSP_SRC_TILE 才能这么干，更大的图必须走画布的分块接口
 * @warning 输出框固定为 dsp_config() 算出来的方形边长，图片超出这个框会被裁掉
 */
static bool dsp_render_core(const dsp_pic_t *pic, const s32 m[3][3],
                            s16 x, s16 y, u8 alpha, u8 blend,
                            const u16 **buf, u16 *w, u16 *h, s16 *ox, s16 *oy)
{
    if (!dsp_ready || pic == NULL || pic->pix == NULL || m == NULL) {
        return false;
    }

    if (dsp_out_size == 0 || dsp_out_argb == NULL || dsp_out_rgb == NULL) {
        TRACE("dsp: not configured (call dsp_config first)\n");
        return false;
    }

    if (pic->w == 0 || pic->h == 0) {
        return false;
    }

    u16 out = dsp_out_size;

    //单缓冲接口也不得把 PSRAM/Flash 源图交给 DE。
    const void *src = pic->pix;
    s32 stride = (s32)pic->w * 4;
    if (!dsp_sram_range(src, (u32)pic->w * pic->h * 4)) {
        if (pic->w > DSP_SRC_TILE || pic->h > DSP_SRC_TILE) {
            TRACE("dsp: large CPU source requires canvas tiled API\n");
            return false;
        }
        for (u16 row = 0; row < pic->h; row++) {
            dsp_src_row_copy(dsp_big_src + (u32)row * DSP_SRC_TILE * 4,
                             (const u8 *)pic->pix + (u32)row * stride,
                             (u32)stride, pic->flash);
        }
        src = dsp_big_src;
        stride = DSP_SRC_TILE * 4;
    }
    if (!dsp_sr_sram(dsp_out_argb, src, pic->w, pic->h, out, out,
                      stride, (s32)out * 4, (s32 (*)[3])m)) {
        return false;
    }

    //② 铺背景色 + DE 混叠（ARGB -> RGB565）
    u16 *rgb = (u16 *)dsp_out_rgb;

    for (u32 i = 0; i < (u32)out * out; i++) {
        rgb[i] = dsp_bg;
    }

    if (!dsp_blend_sram(dsp_out_rgb, dsp_out_argb, out, out,
                        (s32)out * 4, (s32)out * 2, alpha, blend)) {
        return false;
    }

    if (buf) {
        *buf = rgb;
    }

    if (w) {
        *w = out;
    }

    if (h) {
        *h = out;
    }

    if (ox) {
        *ox = (s16)(x - (out / 2));
    }

    if (oy) {
        *oy = (s16)(y - (out / 2));
    }

    return true;
}

/*============================================================================
 * 推屏方式（客户可替换）
 *
 * 默认实现 = 我们 demo 用的：直接写进 LCD。
 * 客户接自己的 GUI / 自己的显示通道时，注册一个回调把它接走即可，例如：
 *   - 把 buf 拷到自己的 framebuffer；
 *   - 交给自己的 GPU/图层合成；
 *   - 或者只取数据做二次处理（缩放、格式转换、截图…）。
 *==========================================================================*/

static dsp_flush_cb_t dsp_flush_cb;             //用户注册的推屏回调（NULL = 用默认）

void dsp_set_flush_cb(dsp_flush_cb_t cb)
{
    dsp_flush_cb = cb;
}

//所有 LCD DMA 源都固定为 SRAM 行缓冲，CPU 负责读取源图/PSRAM 画布。
/* 推屏时"画布->行缓冲"这一段的搬运方式：
 *   1 = 用 GPDMA 整行搬（目标是 SRAM 行缓冲，突发读 PSRAM 比 CPU memcpy 快）
 *   0 = CPU memcpy
 * 注意：只有这一段能用 DMA。显存那一侧不行——800x480 RGB 屏的显存被 burst 写会直接没图像，
 *       所以 lcd_push_line_nogui() 那边仍然是单次 16/32 位写。 */
#ifndef DSP_FLUSH_DMA_COPY_EN
#define DSP_FLUSH_DMA_COPY_EN   1
#endif

/* 行缓冲搬运用哪条 DMA 通道：
 *   0 = GPDMA0（kick+wait，等待期间不关全局中断）
 *   1 = GPDMA1（gpdma1_memcpy 整段阻塞；与 DE 引擎内部共用通道，实测稳定）
 * 注意：这里搬的是"画布 PSRAM -> SRAM 行缓冲"，不是显存，DMA 安全；
 *       显存侧（lcd_fb_write_line_nogui）禁止任何宽字/突发写，否则 halt 8001 死机。 */
#ifndef DSP_FLUSH_DMA_CHAN
#define DSP_FLUSH_DMA_CHAN      1
#endif

//PSRAM nocache(0x20000000 区) -> cache 别名(0x30000000 区)
#define DSP_PSRAM_CACHED(addr)  ((void *)(((u32)(addr) & 0x0FFFFFFFu) | 0x30000000u))

/* gpdma0 的 kick/wait 实现在 GPU 库的 libplatform 里，app 侧链不到（api_gpdma.h 只声明 gpdma1 那套）。
 * 这里按寄存器直接实现"PSRAM 画布 -> SRAM 行缓冲"的 E2I 搬运：
 * kick 后轮询等待，等待期间不关全局中断 —— gpdma0_memcpy 那种"等完成也包在 GLOBAL_INT_DISABLE
 * 里"的写法，480 行/帧会把音频/BT 中断饿死，这里特意不用。 */
//GPDMA0 位定义（与 gpu 库 gpu_gpdma0.h 一致；app 侧 api_gpdma.h 未被本文件包含，故这里自带）
#ifndef GPDMA_DMA_SIZE_SHF
#define GPDMA_DMA_SIZE_SHF      10
#define GPDMA_DONE_SHF          5
#define GPDMA_ERR_SHF           4
#define GPDMA_MODE_SHF          2
#define GPDMA_EN_SHF            0
#define GPDMA_KICK_SHF          0
#define GPDMA_MODE_E2I          2
#endif
void dsp_gpdma0_psram_to_sram(void *dst, const void *src, u32 size)
{
    GPDMA0CON0 = BIT(GPDMA_EN_SHF) | (GPDMA_MODE_E2I << GPDMA_MODE_SHF);
    GPDMA0CON0 |= size << GPDMA_DMA_SIZE_SHF;
    GPDMA0ADR0 = (u32)src;
    GPDMA0ADR1 = (u32)dst;
    GPDMA0KICK = BIT(GPDMA_KICK_SHF);
    while (!(GPDMA0CON0 & BIT(GPDMA_DONE_SHF))) {
        //轮询等待，中断保持开放
    }
    GPDMA0KICK = BIT(GPDMA_DONE_SHF) | BIT(GPDMA_ERR_SHF);
}

void dsp_flush_default(const u16 *buf, u16 w, u16 h, s16 x, s16 y)
{
#if GUI_ENGINE_EN
    //GUI 模式下不能直接写 SPI（会和 GUI 抢屏）。单图请改用画布：
    //  dsp_canvas_begin() + dsp_canvas_draw() + dsp_canvas_bind_picturebox()
    (void)buf; (void)w; (void)h; (void)x; (void)y;
    TRACE("dsp: direct SPI push disabled in GUI mode, use canvas\n");
    return;
#else
    if (buf == NULL || !w || !h) {
        return;
    }
    s32 left = x < 0 ? 0 : x;
    s32 top = y < 0 ? 0 : y;
    s32 right = (s32)x + w;
    s32 bottom = (s32)y + h;
    if (right > GUI_SCREEN_WIDTH) right = GUI_SCREEN_WIDTH;
    if (bottom > GUI_SCREEN_HEIGHT) bottom = GUI_SCREEN_HEIGHT;
    if (left >= right || top >= bottom) return;
    u16 count = (u16)(right - left);
    if (!sys_clk_req(INDEX_GUI, SYS_192M)) {
        TRACE("dsp: LCD clock request failed\n");
        return;
    }
    lcd_window_nogui(left, top, right - 1, bottom - 1);
    lcd_push_start_nogui();
    for (s32 row = top; row < bottom; ) {
        const u16 *src_row = buf + (u32)(row - y) * w + (left - x);
#if DSP_FLUSH_DMA_COPY_EN
        //画布(PSRAM) -> dsp_line(SRAM) 这段往 SRAM 搬，用 GPDMA 突发读比 CPU memcpy 快得多；
        //显存那边仍然由 lcd_push_line_nogui() 按 16 位单次写，不受影响。
        if ((count & 1u) == 0 && (((u32)src_row | (u32)dsp_line) & 3u) == 0) {
#if DSP_FLUSH_DMA_CHAN == 0
            dsp_gpdma0_psram_to_sram(dsp_line, (void *)src_row, count * 2u);
#else
            gpdma1_memcpy(dsp_line, (void *)src_row, count * 2u);
#endif
        } else {
            memcpy(dsp_line, src_row, count * 2u);
        }
#else
        memcpy(dsp_line, src_row, count * 2u);
#endif
        lcd_push_line_nogui(dsp_line, count);
        WDT_CLR();
        row++;

    }
    lcd_push_end_nogui();             //最后一行的同步发送已结束
    sys_clk_free(INDEX_GUI);          //此后其它任务可正常降频
#endif // GUI_ENGINE_EN
}

//渲染 + 推屏（默认推屏，或用户注册的回调）
/**
 * @brief  渲染一帧并立刻推屏（有用户回调就走回调，否则走默认直推）
 * @return true = 渲染并推屏完成；false = 渲染阶段就失败了
 * @note   推屏目标由 dsp_set_flush_cb() 注册的回调决定，没注册就用 dsp_flush_default()
 * @note   推屏是同步阻塞的（整帧推完才返回），耗时与图大小、屏型强相关
 */
static bool dsp_render(const dsp_pic_t *pic, const s32 m[3][3],
                       s16 x, s16 y, u8 alpha, u8 blend)
{
    const u16 *buf = NULL;
    u16 w = 0, h = 0;
    s16 ox = 0, oy = 0;

    if (!dsp_render_core(pic, m, x, y, alpha, blend, &buf, &w, &h, &ox, &oy)) {
        return false;
    }

    if (dsp_flush_cb) {
        dsp_flush_cb(buf, w, h, ox, oy);        //用户自定义推屏
    } else {
        dsp_flush_default(buf, w, h, ox, oy);   //默认：直接推屏
    }

    return true;
}

bool dsp_draw_pic(const dsp_pic_t *pic, const s32 m[3][3], s16 dw, s16 dh,
                  s16 x, s16 y, u8 alpha, u8 blend)
{
    if (pic == NULL || m == NULL) {
        return false;
    }

    //允许画的最大渲染边长 = 输出框 / 1.4142
    u16 limit = (u16)((dsp_out_size * 100) / 141);

    if (limit == 0) {
        TRACE("dsp: not configured\n");
        return false;
    }

    if (dw > limit || dh > limit) {
        //超出当前输出框：按需扩容一次（图片变大了才发生，不会每帧抖）
        if (!dsp_config((u16)pic->w, (u16)pic->h, (u16)(((u32)dw << 8) / pic->w)) ) {
            TRACE("dsp: too big dw:%d dh:%d limit:%d\n", dw, dh, limit);
            return false;
        }

        limit = (u16)((dsp_out_size * 100) / 141);

        if (dw > limit || dh > limit) {
            return false;
        }
    }

    return dsp_render(pic, m, x, y, alpha, blend);
}

bool dsp_draw_pic_x(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                    s16 x, s16 y, u8 alpha, u8 blend)
{
    if (pic == NULL || pic->w == 0) {
        return false;
    }

    if (dsp_out_size == 0) {
        //还没配置：按这张图 + 当前缩放自动配一次
        if (!dsp_config(pic->w, pic->h, zoom_q8)) {
            return false;
        }
    }

    s32 dw = ((s32)pic->w * (s32)zoom_q8) >> 8;
    s32 dh = ((s32)pic->h * (s32)zoom_q8) >> 8;

    if (dw < 1) {
        dw = 1;
    }

    if (dh < 1) {
        dh = 1;
    }

    //超出当前框就扩容（一次性）
    u16 limit = (u16)((dsp_out_size * 100) / 141);

    if (dw > limit || dh > limit) {
        if (!dsp_config(pic->w, pic->h, zoom_q8)) {
            return false;
        }

        limit = (u16)((dsp_out_size * 100) / 141);

        if (dw > limit || dh > limit) {
            return false;                       //扩容后仍装不下（超过 DSP_OUT_LIMIT）
        }
    }

    s32 m[3][3];
    dsp_mat_rotate_scale(m, angle, (s16)pic->w, (s16)pic->h,
                         (s16)dw, (s16)dh, (s16)dsp_out_size, (s16)dsp_out_size);

    return dsp_render(pic, (const s32 (*)[3])m, x, y, alpha, blend);
}

bool dsp_get_info(u16 *max_src_w, u16 *max_src_h, u16 *out_size, u16 *max_draw)
{
    if (max_src_w) {
        *max_src_w = dsp_src_w_max;
    }

    if (max_src_h) {
        *max_src_h = dsp_src_h_max;
    }

    if (out_size) {
        *out_size = dsp_out_size;
    }

    if (max_draw) {
        *max_draw = (u16)((dsp_out_size * 100) / 141);
    }

    return (dsp_out_size != 0);
}

//只渲染不推屏（客户自己要缓冲时用）
bool dsp_draw_pic_to_buf(const dsp_pic_t *pic, const s32 m[3][3], s16 dw, s16 dh,
                         s16 cx, s16 cy, u8 alpha, u8 blend,
                         const u16 **buf, u16 *w, u16 *h, s16 *x, s16 *y)
{
    (void)dw;
    (void)dh;

    return dsp_render_core(pic, m, cx, cy, alpha, blend, buf, w, h, x, y);
}

/*============================================================================
 * 合成画布：多张图先合成到一块 RGB565 缓冲，最后一次性推屏
 *
 * 为什么需要：dsp_draw_pic_x() 每画一张都会先铺背景色再混叠、然后立刻推屏，
 *   所以两张图重叠时，后画的那块矩形会把前面的盖掉，看不到混叠效果。
 *   要测 alpha / 混叠，必须先把多张图合成到同一块缓冲（不清底），再统一推屏。
 *
 * 用法：
 *   dsp_canvas_begin(112, 112, 104, 136);   // 申请画布并定位到屏幕
 *   dsp_set_canvas_bg(0x1082);              // 画布背景色（与屏幕背景独立）
 *   dsp_canvas_clear();                     // 每帧先清一次
 *   dsp_canvas_draw(&pic1, a1, z1, cx1, cy1, 255, GPU_BLEND_NORMAL);
 *   dsp_canvas_draw(&pic2, a2, z2, cx2, cy2, 128, GPU_BLEND_ADD);
 *   dsp_canvas_flush();                     // 一次性推屏
 *==========================================================================*/
static u16 *dsp_canvas;                     //像素起点（GUI 模式下 = 原始指针 + 8）
static void *dsp_canvas_raw;                //分配到的原始指针（含图像头）

#if GUI_ENGINE_EN
static compo_picturebox_t *dsp_canvas_picbox;   //绑定的图像框（NULL = 还没绑）
#endif

static u16 dsp_canvas_w, dsp_canvas_h;
static s16 dsp_canvas_x, dsp_canvas_y;
static u16 dsp_canvas_bg = DSP_DEFAULT_BG;   //画布背景色（独立于 dsp_bg）
static u16 dsp_canvas_rot;                     //渲染旋转角（度，0~359，1° 精度）
static u16 dsp_canvas_orient;                  //屏幕硬件旋转角（度，0/90/180/270；begin 前设置）
static u16 dsp_canvas_log_w;                   //逻辑画布宽（begin 传入；orient 90/270 时物理宽高互换）
static u16 dsp_canvas_log_h;                   //逻辑画布高

#if GUI_ENGINE_EN
//写 RAM 图像头：'P''A' | fmt | w | h（小端）
/**
 * @brief  往画布头部写 8 字节 RAM 图像头（'P''A' + 格式 + 宽 + 高，小端）
 * @note   芯海 GUI 的 compo_picturebox_set_ram() 靠这 8 字节认图，
 *         格式固定 RGB565（0x0002），与截图缓存 cur_scbuf 用的是同一种
 * @note   只有 GUI_ENGINE_EN=1 时才需要、才编译；nogui 的画布是纯像素，没有头
 */
static void dsp_img_hdr_write(void *raw, u16 w, u16 h)
{
    u8 *p = (u8 *)raw;

    p[0] = 'P';
    p[1] = 'A';
    p[2] = (u8)(DSP_IMG_FMT_RGB565 & 0xff);
    p[3] = (u8)(DSP_IMG_FMT_RGB565 >> 8);
    p[4] = (u8)(w & 0xff);
    p[5] = (u8)(w >> 8);
    p[6] = (u8)(h & 0xff);
    p[7] = (u8)(h >> 8);
}

//绑定一个图像框：之后 dsp_canvas_flush() 把画布交给它推屏
void dsp_canvas_bind_picturebox(compo_picturebox_t *picbox)
{
    dsp_canvas_picbox = picbox;
}
#endif // GUI_ENGINE_EN

void dsp_canvas_end(void)
{
    if (dsp_canvas_raw) {
        dsp_mem_free(dsp_canvas_raw);       //必须释放原始指针（含图像头）
        dsp_canvas_raw = NULL;
        dsp_canvas = NULL;
    }

    dsp_canvas_w = 0;
    dsp_canvas_h = 0;
}

bool dsp_canvas_begin(u16 w, u16 h, s16 x, s16 y)
{
    dsp_canvas_end();

    if (w == 0 || h == 0) {
        return false;
    }

#if !DSP_PSRAM_EN
    //画布依赖 PSRAM：没有 PSRAM 就不提供画布，不退回 SRAM
    TRACE("dsp canvas: PSRAM not available (NOC_PSRAM_EN=0)\n");
    return false;
#else
    //画布必须来自 PSRAM；SRAM 模式下不给画布
    if (dsp_mem_mode != DSP_MEM_PSRAM) {
        TRACE("dsp canvas: requires DSP_MEM_PSRAM\n");
        return false;
    }

    //屏幕硬件旋转角 90/270°：物理画布宽高互换（字节数不变），
    //逻辑宽高仍按 begin 调用值，上层继续用横屏坐标画图。
    dsp_canvas_log_w = w;
    dsp_canvas_log_h = h;

    if ((dsp_canvas_orient % 180u) == 90u) {
        u16 t = w;
        w = h;
        h = t;
    }

    u32 pixels = (u32)w * h * 2;

#if GUI_ENGINE_EN
    //GUI 模式：多留 8 字节图像头，推屏时整块交给 compo_picturebox_set_ram()
    u8 *raw = dsp_mem_alloc(DSP_IMG_HDR_SIZE + pixels);

    if (raw == NULL) {
        return false;
    }

    dsp_img_hdr_write(raw, w, h);
    dsp_canvas_raw = raw;
    dsp_canvas = (u16 *)(raw + DSP_IMG_HDR_SIZE);
#else
    //nogui：画布就是纯像素，直接 SPI 推屏
    dsp_canvas = dsp_mem_alloc(pixels);

    if (dsp_canvas == NULL) {
        return false;
    }

    dsp_canvas_raw = dsp_canvas;
#endif

    dsp_canvas_w = w;
    dsp_canvas_h = h;
    dsp_canvas_x = x;
    dsp_canvas_y = y;
    return true;
#endif
}

//画布背景色：和屏幕背景色 dsp_bg 完全独立
void dsp_set_canvas_bg(u16 rgb565)
{
    dsp_canvas_bg = rgb565;
}

u16 dsp_get_canvas_bg(void)
{
    return dsp_canvas_bg;
}

//用配置的画布背景色清屏（每帧先调一次）
void dsp_canvas_clear(void)
{
    if (dsp_canvas == NULL) {
        return;
    }
    s32 y0 = 0;
    s32 y1 = (s32)dsp_canvas_h;

    u16 rgb565 = dsp_canvas_bg;


#if DSP_CLEAR_DMA_EN
    //画布在 PSRAM 是普通内存，突发写没问题（禁止突发的是"显存"，不是画布），
    //所以先把背景色铺进一块 SRAM 行缓冲，再用 GPDMA 分块刷进画布，CPU 不用逐字写。
    //踩过的坑：
    //  1) 每行调一次 1D gpdma1_memcpy（480 次）→ 跑几十秒后 "ERR 80 / resource halt 8001"；
    //  2) 2D 用 src_stride = 0（源行不前进）同样会 halt，怀疑越界把画布后面的内存写坏。
    //现在固定"每次 8 行 + 真实 stride"，目标地址逐块算清楚，不跨出画布。
    if (dsp_canvas_w <= GUI_SCREEN_WIDTH && (dsp_canvas_w & 1u) == 0) {
        u32 rows = DSP_CLEAR_ROWS;
        for (u32 i = 0; i < (u32)dsp_canvas_w * rows; i++) {
            dsp_fill_chunk[i] = rgb565;
        }
        u8 *dst = (u8 *)dsp_canvas + (u32)y0 * dsp_canvas_w * 2u;
        for (u32 y = (u32)y0; y < (u32)y1; y += rows) {
            u32 n = ((u32)y1 - y < rows) ? (u32)y1 - y : rows;
            gpdma1_2d_memcpy(dst, dsp_fill_chunk, (u16)(dsp_canvas_w * 2), dsp_canvas_w * 2, dsp_canvas_w * 2, (u16)n);
            dst += (u32)dsp_canvas_w * n * 2u;
        }
        WDT_CLR();
        return;
    }
#endif
    //CPU 填才需要 192M；DMA 那段不切频（调完立刻降频可能正好卡在 DMA 访存上）
    sys_clk_req(INDEX_USER2, SYS_192M);


    //按 32 位填（PSRAM 非 cache，逐 16 位写太慢）
    u32 v32 = ((u32)rgb565 << 16) | rgb565;
    u32 w32 = (u32)dsp_canvas_w >> 1;
    u32 *p = (u32 *)dsp_canvas + (u32)y0 * w32;

    for (u32 y = (u32)y0; y < (u32)y1; y++) {
        u32 i = w32;
        while (i--) {
            *p++ = v32;
        }
        if (dsp_canvas_w & 1u) {
            dsp_canvas[(u32)y * dsp_canvas_w + dsp_canvas_w - 1] = rgb565;
        }
    }
    sys_clk_free(INDEX_USER2);
    WDT_CLR();
}

/*
 * 统一大小图分块入口。DE 的寄存器矩阵不是普通按行矩阵：
 *   src_x = m00*x + m10*y + m02 (HDR_X_STEP / VDIR_X_STEP)
 *   src_y = m01*x + m11*y + m12 (HDR_Y_STEP / VDIR_Y_STEP)
 * CPU 反算和 DE 必须用同一约定，否则旋转时拷错源区域。
 */
typedef struct {
    u16 x, y, w, h;
} dsp_tile_rect_t;

/**
 * @brief  用 DE 的矩阵约定把目标点 (x,y) 反算成源 x 坐标（Q16.16）
 * @note   DE 的矩阵不是普通按行矩阵，而是 src_x = m00*x + m10*y + m02
 *         （对应寄存器里的 HDR_X_STEP / VDIR_X_STEP / POS），CPU 反算必须用同一约定，
 *         否则一旋转就拷错源区域
 */
static s64 dsp_map_x(const s32 m[3][3], s32 x, s32 y)
{
    return (s64)m[0][0] * x + (s64)m[1][0] * y + m[0][2];
}

/**
 * @brief  用 DE 的矩阵约定把目标点 (x,y) 反算成源 y 坐标（Q16.16）
 * @note   src_y = m01*x + m11*y + m12（HDR_Y_STEP / VDIR_Y_STEP / POS），
 *         与 dsp_map_x() 共用同一套约定，两者必须一起改
 */
static s64 dsp_map_y(const s32 m[3][3], s32 x, s32 y)
{
    return (s64)m[0][1] * x + (s64)m[1][1] * y + m[1][2];
}

/**
 * @brief  在画布上渲染一张图的一个分块（含自动二分重试）
 * @return true = 该块（以及它派生出的所有子块）都渲染完；false = 源采样窗口超限或矩阵溢出
 * @note   一块的流程：反算目标块四角对应的源 AABB（留出双线性采样余量）→ 源块搬进 SRAM
 *         → DE 旋转缩放到 dsp_out_argb → 画布块搬到 SRAM → 混叠 → 写回画布
 * @note   缩小倍数大时源 AABB 会超过 DSP_SRC_TILE，这时把目标块二分后重试，
 *         **不能直接跳过**，否则画面上会出现空洞；显式栈深 16 层，够 64→1 的二分
 * @note   每块都要 WDT_CLR()，因为一帧的总耗时可能超过看门狗周期
 * @warning 目标块尺寸写的是实际 tile 大小而不是 out*out，多写会越界踩坏画布
 */
static bool dsp_canvas_tile(const dsp_pic_t *pic, const s32 base[3][3],
                            s32 cx, s32 cy, dsp_tile_rect_t initial,
                            u8 alpha, u8 blend)
{
    //单块最大64；DFS 每次二分，最多12层。显式栈避免递归挤占主线程栈。
    dsp_tile_rect_t pending[16];
    u8 n = 1;
    pending[0] = initial;
    while (n) {
        dsp_tile_rect_t tile = pending[--n];
        s32 m[3][3];
        memcpy(m, base, sizeof(m));
        s32 ox = (s32)dsp_canvas_x + tile.x + dsp_out_size / 2 - cx;
        s32 oy = (s32)dsp_canvas_y + tile.y + dsp_out_size / 2 - cy;
        s64 pos_x = dsp_map_x(base, ox, oy);
        s64 pos_y = dsp_map_y(base, ox, oy);
        s64 min_x = pos_x, max_x = pos_x, min_y = pos_y, max_y = pos_y;
        for (u8 corner = 1; corner < 4; corner++) {
            s32 u = (corner & 1) ? tile.w - 1 : 0;
            s32 v = (corner & 2) ? tile.h - 1 : 0;
            s64 px = pos_x + (s64)m[0][0] * u + (s64)m[1][0] * v;
            s64 py = pos_y + (s64)m[0][1] * u + (s64)m[1][1] * v;
            if (px < min_x) min_x = px;
            if (px > max_x) max_x = px;
            if (py < min_y) min_y = py;
            if (py > max_y) max_y = py;
        }
        //包含双线性采样邻居和边界余量，防止块间接缝。
        s32 sx0 = (s32)(min_x >> 16) - 1;
        s32 sy0 = (s32)(min_y >> 16) - 1;
        s32 sx1 = (s32)(max_x >> 16) + 3;
        s32 sy1 = (s32)(max_y >> 16) + 3;
        if (sx0 < 0) sx0 = 0;
        if (sy0 < 0) sy0 = 0;
        if (sx1 > pic->w) sx1 = pic->w;
        if (sy1 > pic->h) sy1 = pic->h;
        if (sx0 >= sx1 || sy0 >= sy1) continue; //源图外透明区
        u16 sw = (u16)(sx1 - sx0), sh = (u16)(sy1 - sy0);
        if (sw > DSP_SRC_TILE || sh > DSP_SRC_TILE) {
            //缩小时源范围变大：缩小目标块重试，不能直接跳过留下空洞。
            if (n + 2 > 16 || (tile.w == 1 && tile.h == 1)) {
                TRACE("dsp: source sample window exceeds SRAM capacity\n");
                return false;
            }
            dsp_tile_rect_t other = tile;
            if (tile.w >= tile.h && tile.w > 1) {
                tile.w /= 2;
                other.x += tile.w;
                other.w -= tile.w;
            } else {
                tile.h /= 2;
                other.y += tile.h;
                other.h -= tile.h;
            }
            pending[n++] = other;
            pending[n++] = tile;
            continue;
        }
        s64 local_x = pos_x - ((s64)sx0 << 16);
        s64 local_y = pos_y - ((s64)sy0 << 16);
        if (local_x < (-2147483647LL - 1) || local_x > 2147483647LL ||
            local_y < (-2147483647LL - 1) || local_y > 2147483647LL) {
            return false; //寄存器 Q16.16 的表示边界
        }
        m[0][2] = (s32)local_x;
        m[1][2] = (s32)local_y;
#if DSP_PROFILE_EN
        DSP_PROF_T0();
#endif
        if (!pic->flash && dsp_dma_copy_en) {
            //源图整块 2D 拷贝：ARGB8888，源行跨 pic->w 像素，SRAM 行跨 DSP_SRC_TILE 像素
            gpdma1_2d_memcpy(dsp_big_src, (u8 *)pic->pix + ((u32)sy0 * pic->w + sx0) * 4, (u16)(sw * 4), (int32_t)pic->w * 4, DSP_SRC_TILE * 4, (u16)sh);
        } else {
            //flash 源只能走 os_spiflash_read（普通指针读会取到无效数据），按行搬
            for (u16 row = 0; row < sh; row++) {
                dsp_src_row_copy(dsp_big_src + (u32)row * DSP_SRC_TILE * 4,
                                 (const u8 *)pic->pix + ((u32)(sy0 + row) * pic->w + sx0) * 4,
                                 (u32)sw * 4, pic->flash);
            }
        }
#if DSP_PROFILE_EN
        DSP_PROF_ADD(dsp_prof_src);
#endif
        //只写实际块尺寸，不写一个更大的 out*out 以免越界。
        if (!dsp_sr_sram(dsp_out_argb, dsp_big_src, sw, sh, tile.w, tile.h,
                          DSP_SRC_TILE * 4, (s32)dsp_out_size * 4, m)) return false;
#if DSP_PROFILE_EN
        DSP_PROF_ADD(dsp_prof_de);
#endif
        u32 offset = (u32)tile.y * dsp_canvas_w + tile.x;
        if (dsp_dma_copy_en) {
            //画布块 PSRAM -> SRAM（DE 只能访问 SRAM）
            gpdma1_2d_memcpy(dsp_big_stage, dsp_canvas + offset, (u16)(tile.w * 2), (int32_t)dsp_canvas_w * 2, DSP_TILE_MAX * 2, (u16)tile.h);
        } else {
            for (u16 row = 0; row < tile.h; row++) {
                memcpy(dsp_big_stage + (u32)row * DSP_TILE_MAX,
                       dsp_canvas + offset + (u32)row * dsp_canvas_w, tile.w * 2u);
            }
        }
#if DSP_PROFILE_EN
        DSP_PROF_ADD(dsp_prof_rd);
#endif
        if (!dsp_blend_sram(dsp_big_stage, dsp_out_argb, tile.w, tile.h,
                            (s32)dsp_out_size * 4, DSP_TILE_MAX * 2, alpha, blend)) return false;
#if DSP_PROFILE_EN
        DSP_PROF_ADD(dsp_prof_de);
#endif
        if (dsp_dma_copy_en) {
            //混叠结果 SRAM -> PSRAM 画布
            gpdma1_2d_memcpy(dsp_canvas + offset, dsp_big_stage, (u16)(tile.w * 2), DSP_TILE_MAX * 2, (int32_t)dsp_canvas_w * 2, (u16)tile.h);
        } else {
            for (u16 row = 0; row < tile.h; row++) {
                memcpy(dsp_canvas + offset + (u32)row * dsp_canvas_w,
                       dsp_big_stage + (u32)row * DSP_TILE_MAX, tile.w * 2u);
            }
        }
#if DSP_PROFILE_EN
        DSP_PROF_ADD(dsp_prof_wr);
        dsp_prof_tiles++;
#endif
        WDT_CLR();
    }
    return true;
}

/* dsp_canvas_draw_big 的分块步进状态：把大图分块渲染拆成单 tile 步进。
 * （曾用于"draw 与 flush 流水线重叠"实验，现已不用流水线；
 *   保留为 draw_big 的内部实现，供以后需要增量渲染时复用。） */
typedef struct {
    const dsp_pic_t *pic;
    s16 angle, cx, cy;
    u16 zoom_q8;
    u8 alpha, blend;
    s32 m[3][3];                 //当帧矩阵（begin 时算好）
    u16 step;                    //tile 步长
    s32 x0, y0, x1, y1;          //画布上的包围盒（exclusive 上界）
    s32 cur_x, cur_y;            //下一个 tile 的位置
    bool valid;                  //状态机有效（还有/可能还有 tile）
    bool failed;                 //渲染中途失败
} dsp_canvas_step_t;

//建立一图的步进状态；参数非法返回 false（valid=false）。"合法但无需渲染"
//（alpha=0 / 完全屏外）也返回 true，只是 next 立即返回 false。
/**
 * @brief  建立一张图的分块步进状态（算好矩阵、包围盒与步长）
 * @return true = 状态可用（注意 alpha=0 或完全屏外也算 true，只是 next 立刻返回 false）；
 *         false = 参数非法、画布/输出框未就绪、尺寸超 s16 表示范围或行列式非正
 * @note   屏幕硬件旋转角（dsp_canvas_orient）在这里把逻辑坐标映射进物理画布；
 *         画布渲染旋转角（dsp_canvas_rot）在这里叠加进 DE 矩阵，两者都只改矩阵，
 *         不动画布缓冲，也不需要整帧临时缓冲
 * @note   包围盒是从实际寄存器矩阵反求的，不用 dw/2 这种近似——奇数源尺寸、
 *         亚像素中心和大缩放都会让近似框漏掉有效像素
 * @warning 90/270° 时物理画布宽高已互换，上层仍按逻辑宽高的坐标画图，
 *          这里负责换算；调用方不要自己再换一次
 */
static bool dsp_canvas_draw_step_begin(dsp_canvas_step_t *st, const dsp_pic_t *pic,
                                s16 angle, u16 zoom_q8, s16 cx, s16 cy,
                                u8 alpha, u8 blend)
{
    st->valid = false;
    st->failed = false;
#if !DSP_PSRAM_EN
    //画布路径依赖 PSRAM，没有 PSRAM 时任何绘制都失败
    return false;
#else
    if (!dsp_ready || !dsp_canvas || !pic || !pic->pix || !pic->w || !pic->h ||
        !zoom_q8 || !dsp_out_size || !dsp_out_argb) return false;

    //屏幕硬件旋转角（方案A 整幅换方向）：90/270 时物理画布宽高已互换，
    //这里把逻辑坐标按角点对齐映射进物理画布（1:1、不裁边），图片角度同步叠加。
    u16 orient = dsp_canvas_orient;
    if (orient) {
        s32 lx = (s32)cx - (s32)dsp_canvas_x;
        s32 ly = (s32)cy - (s32)dsp_canvas_y;

        if (orient == 90) {                         //顺时针 90°
            cx = (s16)((s32)dsp_canvas_x + (s32)dsp_canvas_log_h - 1 - ly);
            cy = (s16)((s32)dsp_canvas_y + lx);
            angle = (s16)((angle + 900) % 3600);
        } else if (orient == 180) {
            cx = (s16)((s32)dsp_canvas_x + (s32)dsp_canvas_log_w - 1 - lx);
            cy = (s16)((s32)dsp_canvas_y + (s32)dsp_canvas_log_h - 1 - ly);
            angle = (s16)((angle + 1800) % 3600);
        } else if (orient == 270) {                 //顺时针 270°
            cx = (s16)((s32)dsp_canvas_x + ly);
            cy = (s16)((s32)dsp_canvas_y + (s32)dsp_canvas_log_w - 1 - lx);
            angle = (s16)((angle + 2700) % 3600);
        }
    }

    //画布渲染旋转角（1° 精度）叠加进 DE 矩阵：内容整体绕画布中心转，
    //画布缓冲、推屏路径不变，不需要整帧临时缓冲。
    u16 rot = dsp_canvas_rot;                       //度（0~359）
    if (rot) {
        s16 deg10 = (s16)(rot * 10);                //0.1° 单位（与 DE 角度一致）
        s32 c = COS(deg10);                         //Q16
        s32 s = SIN(deg10);
        s32 dx = (s32)cx - (s32)dsp_canvas_x - dsp_canvas_w / 2;
        s32 dy = (s32)cy - (s32)dsp_canvas_y - dsp_canvas_h / 2;
        //正角度 = 顺时针（屏幕坐标 y 向下）：(dx,dy) -> (dx*c - dy*s, dx*s + dy*c)
        cx = (s16)((s32)dsp_canvas_x + dsp_canvas_w / 2 + ((dx * c - dy * s) >> 16));
        cy = (s16)((s32)dsp_canvas_y + dsp_canvas_h / 2 + ((dx * s + dy * c) >> 16));
        angle = (s16)((angle + deg10) % 3600);
    }

    st->pic = pic;
    st->angle = angle;
    st->cx = cx;
    st->cy = cy;
    st->zoom_q8 = zoom_q8;
    st->alpha = alpha;
    st->blend = blend;
    if (!alpha) {
        st->cur_y = 1; st->y1 = 1;      //无需渲染：零 tile 状态
        st->valid = true;
        return true;
    }
    u32 dw = ((u32)pic->w * zoom_q8) >> 8;
    u32 dh = ((u32)pic->h * zoom_q8) >> 8;
    if (!dw) dw = 1;
    if (!dh) dh = 1;
    //现有矩阵工具参数为 s16；超出表示能力要明确失败，不截断/溢出。
    if (pic->w > 32767 || pic->h > 32767 || dw > 32767 || dh > 32767) {
        return false;
    }
    dsp_mat_rotate_scale(st->m, angle, pic->w, pic->h, (s16)dw, (s16)dh,
                         dsp_out_size, dsp_out_size);
    //从实际寄存器矩阵反求包围框，不用 dw/2 的近似。
    //奇数源尺寸、亚像素中心和大缩放会使近似框漏掉有效像素。
    s64 det = (s64)st->m[0][0] * st->m[1][1] - (s64)st->m[1][0] * st->m[0][1];
    if (det <= 0) return false;
    s32 x0 = 2147483647, y0 = 2147483647;
    s32 x1 = -2147483647, y1 = -2147483647;
    for (u8 corner = 0; corner < 4; corner++) {
        s64 sx = ((corner & 1) ? ((s64)pic->w << 16) : -65536LL) - st->m[0][2];
        s64 sy = ((corner & 2) ? ((s64)pic->h << 16) : -65536LL) - st->m[1][2];
        s64 nx = (s64)st->m[1][1] * sx - (s64)st->m[1][0] * sy;
        s64 ny = -(s64)st->m[0][1] * sx + (s64)st->m[0][0] * sy;
        //有符号 floor 除法，不依赖负数截断方向。
        s32 px = dsp_floor_ratio(nx, det);
        s32 py = dsp_floor_ratio(ny, det);
        px += (s32)cx - dsp_out_size / 2 - dsp_canvas_x;
        py += (s32)cy - dsp_out_size / 2 - dsp_canvas_y;
        if (px < x0) x0 = px;
        if (px > x1) x1 = px;
        if (py < y0) y0 = py;
        if (py > y1) y1 = py;
    }
    x0 -= 2; y0 -= 2;
    x1 += 3; y1 += 3; //exclusive 上界，保留采样边缘
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > dsp_canvas_w) x1 = dsp_canvas_w;
    if (y1 > dsp_canvas_h) y1 = dsp_canvas_h;
    st->x0 = x0; st->y0 = y0; st->x1 = x1; st->y1 = y1;
    st->cur_x = x0; st->cur_y = y0;
    st->step = dsp_out_size < 64 ? dsp_out_size : 64;
    st->valid = true;
    return true;
#endif // DSP_PSRAM_EN
}

//渲染下一个 tile：true = 还有剩余；false = 该图完成或失败（看 st->failed/valid）
/**
 * @brief  渲染下一个 tile
 * @return true = 还有剩余 tile；false = 本图已渲染完或失败（失败看 st->failed）
 * @note   每块前后各申请/释放一次 INDEX_USER2 的 192M 时钟——分块渲染是 CPU + PSRAM
 *         搬运最密集的一段，抬频跑完立刻放开；与推屏交错时只是引用计数，不会反复升降频
 * @note   步长取 dsp_out_size 与 64 的较小者，即单块目标边长不超过 DE 工作块
 */
static bool dsp_canvas_draw_step_next(dsp_canvas_step_t *st)
{
    if (!st->valid) return false;
    if (st->cur_y >= st->y1) {           //全部 tile 渲染完
        st->valid = false;
        return false;
    }
    s32 x = st->cur_x;
    s32 y = st->cur_y;
    dsp_tile_rect_t tile = {(u16)x, (u16)y,
        (u16)((st->x1 - x < st->step) ? st->x1 - x : st->step),
        (u16)((st->y1 - y < st->step) ? st->y1 - y : st->step)};
    //分块渲染是 CPU + PSRAM 搬运最密集的一段，整块抬到 192M 跑，画完立刻放开。
    //流水线场景下与 flush 交错执行，此时 flush 持着 INDEX_GUI 的 192M 申请，
    //这里的 req/free 只是引用计数，不会引起实际升降频。
    sys_clk_req(INDEX_USER2, SYS_192M);
    bool ok = dsp_canvas_tile(st->pic, (const s32 (*)[3])st->m, st->cx, st->cy,
                              tile, st->alpha, st->blend);
    sys_clk_free(INDEX_USER2);
    if (!ok) {
        st->failed = true;
        st->valid = false;
        return false;
    }
    st->cur_x += st->step;
    if (st->cur_x >= st->x1) {
        st->cur_x = st->x0;
        st->cur_y += st->step;
    }
    return (st->cur_y < st->y1);
}

bool dsp_canvas_draw_big(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                         s16 cx, s16 cy, u8 alpha, u8 blend)
{
    dsp_canvas_step_t st;
    if (!dsp_canvas_draw_step_begin(&st, pic, angle, zoom_q8, cx, cy, alpha, blend)) {
        return false;
    }
    while (dsp_canvas_draw_step_next(&st)) {
    }
    return !st.failed;
}

bool dsp_canvas_draw(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                     s16 cx, s16 cy, u8 alpha, u8 blend)
{
    //统一入口：小图也要暂存源图，不能因为缩小就把 PSRAM 地址交给 DE。
    return dsp_canvas_draw_big(pic, angle, zoom_q8, cx, cy, alpha, blend);
}

void dsp_canvas_flush(void)
{
    if (!dsp_canvas) return;

#if GUI_ENGINE_EN
    //芯海 GUI：屏幕归 GUI 管，画布（带 8 字节图像头）交给图像框，
    //由 GUI 合成后在它自己的刷新里推屏。PSRAM 缓冲可以直接给。
    if (dsp_canvas_picbox) {
        compo_picturebox_set_ram(dsp_canvas_picbox, dsp_canvas_raw);
        return;
    }

    TRACE("dsp canvas: picturebox not bound, frame dropped\n");
#else
    if (dsp_flush_cb) {
        dsp_flush_cb(dsp_canvas, dsp_canvas_w, dsp_canvas_h, dsp_canvas_x, dsp_canvas_y);
    } else {
        dsp_flush_default(dsp_canvas, dsp_canvas_w, dsp_canvas_h, dsp_canvas_x, dsp_canvas_y);
    }
#endif
}

//把画布缓冲交给客户：客户可以直接读写，改完再 dsp_canvas_flush()
bool dsp_canvas_get(u16 **buf, u16 *w, u16 *h, s16 *x, s16 *y)
{
    if (dsp_canvas == NULL) {
        return false;
    }

    if (buf) {
        *buf = dsp_canvas;
    }

    if (w) {
        *w = dsp_canvas_w;
    }

    if (h) {
        *h = dsp_canvas_h;
    }

    if (x) {
        *x = dsp_canvas_x;
    }

    if (y) {
        *y = dsp_canvas_y;
    }

    return true;
}

/* 画布渲染旋转角（度，0~359，1° 精度；顺时针）。
 * 只改 DE 渲染矩阵：之后 dsp_canvas_draw() 渲染出的内容自动跟着转，
 * 画布缓冲、推屏路径不变，不需要整帧临时缓冲。 */
void dsp_canvas_set_rotate(u16 deg)
{
    dsp_canvas_rot = deg % 360;
}

u16 dsp_canvas_get_rotate(void)
{
    return dsp_canvas_rot;
}

/* 屏幕硬件旋转角（方案A 整幅换方向）。只认 0/90/180/270（360 等同 0）。
 * begin 之前调用 = 只记录方向、begin 生效；画布已开后也支持切换：
 * 90/270 时物理画布宽高互换，上层仍按逻辑宽高（begin 传入值）的坐标画图，
 * 接口做角点对齐映射，跨组切换自动按原逻辑宽高重开画布。 */
bool dsp_canvas_set_orient(u16 deg)
{
    deg %= 360;

    if (deg != 0 && deg != 90 && deg != 180 && deg != 270) {
        return false;       //只支持 90° 的整数倍
    }

    if (dsp_canvas == NULL) {
        //画布还没开：只记录方向，begin 时生效
        dsp_canvas_orient = deg;
        return true;
    }

    //画布已开：同组切换（0<->180、90<->270）只换映射方向，物理宽高不变；
    //跨组切换（90/270 需要宽高互换）按原逻辑宽高和位置原地重开缓冲
    //（旧内容作废——画布本来每帧清屏）。
    u16 old = dsp_canvas_orient;

    if ((old % 180u) == (deg % 180u)) {
        dsp_canvas_orient = deg;
        return true;
    }

    u16 lw = dsp_canvas_log_w;
    u16 lh = dsp_canvas_log_h;
    s16 x = dsp_canvas_x;
    s16 y = dsp_canvas_y;
    dsp_canvas_orient = deg;        //先切方向，begin 按新方向决定物理宽高
    return dsp_canvas_begin(lw, lh, x, y);
}

u16 dsp_canvas_get_orient(void)
{
    return dsp_canvas_orient;
}

bool dsp_canvas_get_log(u16 *w, u16 *h)
{
    if (dsp_canvas == NULL) {
        return false;
    }

    if (w) {
        *w = dsp_canvas_log_w;
    }

    if (h) {
        *h = dsp_canvas_log_h;
    }

    return true;
}

#endif // GUI_USE_DE_API
