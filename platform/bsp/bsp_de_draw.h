/**
 * @file    bsp_de_draw.h
 * @brief   图片直绘接口：不依赖 GUI 组件，直接把图按旋转/缩放/透明度画到屏上
 * @details 本层只用到屏幕驱动 + DE 硬件：SR 通道做旋转缩放、BLEND 通道做 alpha 与
 *          混合方式，最后由 CPU/SPI 推屏。因为不碰 compo_* / os_gui_*，no_gui 工程
 *          也能用同一套接口。
 *          输出外接框按「源图最大尺寸 + 最大缩放」动态算出来（dsp_config），
 *          框一旦配好就固定不变，图心稳定不抖，只有换更大的图才重新分配。
 * @note    内存：外接框 out×out，缓冲 = out*out*4（ARGB）+ out*out*2（RGB565）。
 *          例：40×40 图、1.4 倍 → out=88 → 约 46KB。
 *          DE 与 SPI 始终只访问 SRAM；PSRAM 只存源图/画布，由 CPU 分块搬运。
 * @note    典型用法：dsp_set_bg(0x1082) → dsp_begin() → dsp_config(40, 40, 358)
 *          → dsp_draw_pic_x(&pic, angle, zoom, x, y, 255, GPU_BLEND_NORMAL) → dsp_end()。
 * @warning 显示主线程串行调用，不允许并发，也不允许在中断里分配缓冲或绘图。
 */
#ifndef _DSP_DRAW_H
#define _DSP_DRAW_H

/* 没在 config.h 里配置就当作不启用，避免没配就把 DE 代码编进来 */
#ifndef GUI_USE_DE_API
#define GUI_USE_DE_API      0
#endif

#ifndef GUI_ENGINE_EN
#define GUI_ENGINE_EN       0
#endif

#if GUI_USE_DE_API

/*============================================================================
 * bsp_de_draw.h -- 图片直绘接口（对外公开 API）
 *
 * 特点：
 *   - 不依赖任何 GUI 组件接口（compo_* / os_gui_*），只用屏幕驱动 + DE 硬件
 *   - 一次调用完成：图片 + 旋转/缩放矩阵 + 透明度 + 混合方式 -> 直接画到屏幕
 *   - 内部用 DE 的 SR 通道做旋转/缩放，BLEND 通道做 alpha/混合，CPU 推屏
 *   - 输出框按"图片尺寸 + 最大缩放"动态配置（不用预先写死）：
 *       dsp_config(图片最大宽, 最大高, 最大缩放) -> 内部算外接框、申请缓冲
 *     框一旦配置好就固定不变（图心稳定，不会抖），只有图片变大时才重新分配。
 *
 * 内存：外接框 out x out，缓冲 = out*out*4 (ARGB) + out*out*2 (RGB565)
 *   例：40x40 图、1.4 倍 -> out=88 -> 约 46KB
 *   DE/SPI 始终只访问 SRAM；PSRAM 只存源图/画布，经 CPU 分块搬运。
 *
 * 用法：
 *   dsp_set_bg(0x1082);
 *   dsp_begin();
 *   dsp_config(40, 40, 358);                      // 最大 40x40 图、1.4 倍缩放（Q8.8）
 *   dsp_pic_t pic = { .pix = argb_buf, .w = 40, .h = 40 };
 *   dsp_draw_pic_x(&pic, angle, zoom, x, y, 255, GPU_BLEND_NORMAL);
 *   dsp_end();
 *
 * 调用约束：显示主线程串行调用，不允许并发，也不允许在 ISR 里分配/绘图。
 *==========================================================================*/

#define DSP_MAX_SRC_W       256         //单张源图最大宽（编译期上限）
#define DSP_MAX_SRC_H       256         //单张源图最大高（编译期上限）
#define DSP_OUT_LIMIT       256         //输出外接框上限（编译期上限；实际还受可用堆限制）
#define DSP_DEFAULT_BG      0x1082      //默认背景色（RGB565）
#define DSP_OUT_ALIGN       8           //输出框按 8 像素对齐（框尺寸稳定，避免抖动）

/**
 * @brief  源图描述（源格式固定 ARGB8888，A 在 bit[31:24]）
 * @note   flash = true 时 pix 是 flash 地址，内部用 os_spiflash_read() 按行搬到 SRAM
 *         源块——flash 不能用普通指针读，也不能给 DE 直接访问；这样源图不占常驻缓冲，
 *         代价是每块多几次 flash 读、帧率略低。flash = false 时 pix 指向 SRAM 或
 *         PSRAM，按普通内存 memcpy 暂存。
 */

typedef struct {
    const void *pix;    // 源图像素首地址（ARGB8888），位置由 flash 标志决定
    u16 w;              // 源图宽（像素）
    u16 h;              // 源图高（像素）
    bool flash;         // true = pix 是 flash 地址，按行读进 SRAM
} dsp_pic_t;

/**
 * @brief  源图/画布的存储模式（不是 DE 寄存器的内存模式）
 * @note   DE 的源块、输出块、混叠块和 SPI 行缓冲始终在 SRAM；PSRAM 模式下
 *         dsp_config() 固定申请 64x64 SRAM 工作块，不随大图增大。设置模式后再申请
 *         用户缓冲/画布，dsp_mfree 按实际指针归属释放。PSRAM 池默认 256KB，
 *         申请失败返回 NULL，不会暗中回退到 SRAM。
 * @warning 没有 PSRAM（NOR_PSRAM_EN=0）时池子不编译，dsp_set_mem_mode(DSP_MEM_PSRAM)
 *          会被拒绝，画布接口一律失败——不会用 SRAM 冒充 PSRAM，调用方应在这种
 *          构建里直接隐藏画布相关入口。
 */

typedef enum {
    DSP_MEM_SRAM  = 0,     // 用户缓冲/画布来自 SRAM 用户堆
    DSP_MEM_PSRAM = 1,     // 用户缓冲/画布来自 PSRAM 的 TLSF 池
} dsp_mem_mode_t;

/*---------------------------------------------------------------------------
 * 内存管理
 *-------------------------------------------------------------------------*/

/**
 * @brief  设置后续用户缓冲与画布从哪个堆申请
 * @param  mode DSP_MEM_SRAM = 走 SRAM 用户堆；DSP_MEM_PSRAM = 走 PSRAM 的 TLSF 池
 * @note   只影响「以后」的申请，已经申请出来的缓冲不受影响；
 *         编译时没有 PSRAM（NOR_PSRAM_EN=0）还传 PSRAM，会被拒绝并保持原模式（打一行 TRACE）。
 * @warning 画布接口只认 PSRAM 模式，SRAM 模式下调 dsp_canvas_begin() 会直接失败。
 */

void dsp_set_mem_mode(dsp_mem_mode_t mode);

/**
 * @brief  查当前用户缓冲/画布从哪个堆申请
 * @return DSP_MEM_SRAM 或 DSP_MEM_PSRAM
 */

dsp_mem_mode_t dsp_get_mem_mode(void);

/**
 * @brief  按当前内存模式申请一块缓冲
 * @param  size 字节数
 * @return 缓冲首地址；NULL = 申请失败（含「没有 PSRAM 却选了 PSRAM 模式」）
 * @note   客户存大图、存中间结果时用这个，不要直接调 ab_zalloc：模式切换后申请位置
 *         才会跟着走，释放也必须配对调 dsp_mfree()。
 */

void *dsp_malloc(u32 size);

/**
 * @brief  释放 dsp_malloc() 申请的缓冲
 * @param  ptr dsp_malloc() 的返回值；传 NULL 安全忽略
 * @note   按指针实际归属的堆释放，SRAM/PSRAM 两种缓冲都能正确回收。
 * @warning 只能释放 dsp_malloc() 给的指针，别拿它释放堆里其它来源的内存。
 */

void dsp_mfree(void *ptr);

/*---------------------------------------------------------------------------
 * 初始化 / 基础配置
 *-------------------------------------------------------------------------*/

/**
 * @brief  设直绘时的背景色（dsp_draw_pic* 会先用它铺满目标矩形）
 * @param  rgb565 颜色，RGB565
 * @note   与 dsp_set_canvas_bg() 是两套独立配置，互不影响：改这个不动画布底图。
 */

void dsp_set_bg(u16 rgb565);

/**
 * @brief  初始化 DE 通道（不申请缓冲）
 * @return true = 成功；false = 硬件未就绪
 * @note   只做通道类初始化，真正占内存的输出框在 dsp_config() 里按需申请，
 *         所以可以先 begin、再按当前图片尺寸 config。
 */

bool dsp_begin(void);

/**
 * @brief  退出并释放 DE 相关资源
 * @note   与 dsp_begin() 成对；调用后要再用必须重新 begin + config。
 */

void dsp_end(void);

/**
 * @brief  按「源图最大尺寸 + 最大缩放」算出并申请输出外接框
 * @param  max_src_w    需要支持的源图最大宽（像素）
 * @param  max_src_h    需要支持的源图最大高（像素）
 * @param  max_zoom_q8  需要支持的最大缩放，Q8.8（256 = 1.0 倍）
 * @return true = 配置成功、缓冲已就绪；false = 内存不足（保留原配置）
 * @note   外接框 = 1.4142 × 最大渲染边长 + 4，按 DSP_OUT_ALIGN 对齐，上限 DSP_OUT_LIMIT；
 *         尺寸没变就不重新分配，所以每次画图前都调一次也不用自己记状态。
 * @warning 框一旦定下就固定不变（图心不抖），换更大的图必须重新 config 一次。
 */

bool dsp_config(u16 max_src_w, u16 max_src_h, u16 max_zoom_q8);

/**
 * @brief  整屏填充
 * @param  rgb565 填充色，RGB565
 * @note   直接写屏，不经过画布，也不清画布缓冲。
 */

void dsp_clear(u16 rgb565);

/**
 * @brief  填充一块矩形（直接写屏）
 * @param  x      矩形左上角屏幕坐标 x
 * @param  y      矩形左上角屏幕坐标 y
 * @param  w      矩形宽（像素）
 * @param  h      矩形高（像素）
 * @param  rgb565 填充色，RGB565
 * @note   与 dsp_clear() 走同一条推屏通路，会被自定义推屏回调接管。
 */

void dsp_fill_rect(s16 x, s16 y, u16 w, u16 h, u16 rgb565);

/*---------------------------------------------------------------------------
 * 绘图
 *-------------------------------------------------------------------------*/

/**
 * @brief  按 3x3 矩阵画一张图（旋转/缩放/平移全由矩阵表达）
 * @param  pic   源图（ARGB8888，可来自 flash）
 * @param  m     3x3 矩阵，Q16.16，方向是「目标 → 源」的逆映射
 * @param  dw    渲染宽（缩放后的像素宽）
 * @param  dh    渲染高（缩放后的像素高）
 * @param  x     图片中心屏幕坐标 x
 * @param  y     图片中心屏幕坐标 y
 * @param  alpha 全局透明度 0~255
 * @param  blend 混合方式，见 GPU_BLEND_*（NORMAL / ADD 等）
 * @return true = 已画完并推屏；false = 参数非法或内存不足
 * @note   矩阵方向必须与 DE 寄存器一致（用目标坐标反算源坐标），写反了会画出镜像。
 * @warning 一次调用就「铺背景 + 混叠 + 推屏」，多张图重叠时后画的会盖掉前面的；
 *          要看重叠效果请改用 dsp_canvas_draw()。
 */

bool dsp_draw_pic(const dsp_pic_t *pic, const s32 m[3][3], s16 dw, s16 dh,
                  s16 x, s16 y, u8 alpha, u8 blend);

/**
 * @brief  按「角度 + 缩放」画一张图（最常用的入口）
 * @param  pic     源图（ARGB8888，可来自 flash）
 * @param  angle   旋转角，0.1 度单位（0~3599）
 * @param  zoom_q8 缩放，Q8.8（256 = 1.0 倍）
 * @param  x       图片中心屏幕坐标 x
 * @param  y       图片中心屏幕坐标 y
 * @param  alpha   全局透明度 0~255
 * @param  blend   混合方式，见 GPU_BLEND_*
 * @return true = 已画完并推屏；false = 参数非法或内存不足
 * @note   内部先按参数生成逆映射矩阵再走 dsp_draw_pic()，等价于手写矩阵的常见情形。
 * @warning 渲染尺寸不能超过 dsp_config() 配的最大边长，超了直接返回 false。
 */

bool dsp_draw_pic_x(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                    s16 x, s16 y, u8 alpha, u8 blend);

/**
 * @brief  把 3x3 矩阵置为单位阵
 * @param  m 目标矩阵，s32[3][3]（Q16.16），由本函数就地填成单位阵
 * @note   单位阵 = 不旋转、不缩放、1:1 映射，用作自己拼矩阵的起点。
 */

void dsp_mat_identity(s32 m[3][3]);

/**
 * @brief  生成「旋转 + 缩放 + 平移」的逆映射矩阵
 * @param  m     目标矩阵，Q16.16
 * @param  angle 旋转角，0.1 度单位
 * @param  sw    源图宽
 * @param  sh    源图高
 * @param  dw    目标渲染宽
 * @param  dh    目标渲染高
 * @param  cw    画布/输出框宽（用来求中心）
 * @param  ch    画布/输出框高（用来求中心）
 * @note   生成的是「目标 → 源」方向的矩阵，可直接喂给 dsp_draw_pic()。
 */

void dsp_mat_rotate_scale(s32 m[3][3], s16 angle, s16 sw, s16 sh, s16 dw, s16 dh,
                          s16 cw, s16 ch);

/**
 * @brief  查询当前输出框配置
 * @param  max_src_w 输出：源图宽上限
 * @param  max_src_h 输出：源图高上限
 * @param  out_size  输出：输出框边长
 * @param  max_draw  输出：可以画的最大渲染边长
 * @return true = 已配置；false = 还没调过 dsp_config()（此时输出的值无意义）
 */

bool dsp_get_info(u16 *max_src_w, u16 *max_src_h, u16 *out_size, u16 *max_draw);

/*---------------------------------------------------------------------------
 * 推屏方式（客户可替换）
 *
 * dsp_draw_pic*() 内部会：DE 渲染 -> 混叠 -> 推屏。最后这步"推屏"可以换掉：
 * 注册一个回调，把混合好的 RGB565 缓冲交给自己的显示通道处理（拷到自己的
 * framebuffer / 交给 GPU 合成 / 二次处理都行）。
 *   - 不注册（NULL）= 默认实现：直接逐行写 LCD；
 *   - 注册后 = 用你的实现，dsp 内部不再碰 LCD。
 *
 * nogui 默认推屏和 dsp_fill_rect() 在显示事务内申请 SYS_192M，最后一次同步
 * 发送结束后释放 INDEX_GUI；不修改全局基础时钟，实际降频由其它任务仍持有的
 * 时钟申请决定。自定义回调须管理自身通道的工作时钟及 DMA 缓冲生命周期。
 * GUI 的推屏时钟仍由 GUI 框架管理。
 *-------------------------------------------------------------------------*/

/**
 * @brief  推屏回调：把一块混叠好的 RGB565 缓冲交给调用方自己的显示通道
 * @param  buf 像素首地址（RGB565，行宽 = w）
 * @param  w   缓冲宽（像素）
 * @param  h   缓冲高（像素）
 * @param  x   该缓冲对应屏幕左上角 x
 * @param  y   该缓冲对应屏幕左上角 y
 * @note   回调内部自行处理失败，所以没有返回值；屏幕上画什么完全由实现决定
 *         （拷进自己的 framebuffer、交给 GPU 合成、二次处理都行）。
 * @warning 缓冲只在回调期间有效，需要异步使用时必须自己拷走。
 */

typedef void (*dsp_flush_cb_t)(const u16 *buf, u16 w, u16 h, s16 x, s16 y);

/**
 * @brief  注册自定义推屏回调
 * @param  cb 回调函数；传 NULL = 恢复默认（直接逐行写 LCD）
 * @note   注册后 dsp_draw_pic*() 不再直接碰 LCD，推屏完全交给回调。
 * @warning 自定义回调要自己管理显示通道的工作时钟与 DMA 缓冲生命周期。
 */

void dsp_set_flush_cb(dsp_flush_cb_t cb);

/**
 * @brief  默认推屏实现（直接逐行写 LCD），也可被客户复用
 * @param  buf 像素首地址（RGB565，行宽 = w）
 * @param  w   缓冲宽（像素）
 * @param  h   缓冲高（像素）
 * @param  x   该缓冲对应屏幕左上角 x
 * @param  y   该缓冲对应屏幕左上角 y
 * @note   就是「不注册回调」时用的那份；客户实现自己的推屏时可以先调它兜底。
 */

void dsp_flush_default(const u16 *buf, u16 w, u16 h, s16 x, s16 y);

/**
 * @brief  只渲染不推屏：拿混叠好的 RGB565 缓冲自己处理
 * @param  pic   源图（ARGB8888，可来自 flash）
 * @param  m     3x3 矩阵，Q16.16，「目标 → 源」逆映射
 * @param  dw    渲染宽（像素）
 * @param  dh    渲染高（像素）
 * @param  cx    图片中心屏幕坐标 x
 * @param  cy    图片中心屏幕坐标 y
 * @param  alpha 全局透明度 0~255
 * @param  blend 混合方式，见 GPU_BLEND_*
 * @param  buf   输出：内部混叠好的 RGB565 缓冲首地址
 * @param  w     输出：缓冲宽（像素）
 * @param  h     输出：缓冲高（像素）
 * @param  x     输出：缓冲对应屏幕左上角 x
 * @param  y     输出：缓冲对应屏幕左上角 y
 * @return true = 成功；false = 参数非法或内存不足
 * @warning buf 指向内部缓冲，只在下次 dsp_* 调用前有效，不要保存这个指针。
 */

bool dsp_draw_pic_to_buf(const dsp_pic_t *pic, const s32 m[3][3], s16 dw, s16 dh,
                         s16 cx, s16 cy, u8 alpha, u8 blend,
                         const u16 **buf, u16 *w, u16 *h, s16 *x, s16 *y);

/*---------------------------------------------------------------------------
 * 合成画布（多图重叠 / 混叠测试用）
 *
 * dsp_draw_pic_x() 每张图都会"铺背景 -> 混叠 -> 立刻推屏"，两张图重叠时
 * 后画的矩形会把前面的盖掉，看不到 alpha/混叠效果。要测重叠，用画布：先把
 * 多张图合成到同一块缓冲（不清底），最后统一推屏。
 *
 * 内存：画布 = w*h*2 字节，另外还要一块 DE 输出框（out*out*6）。
 *   例：画布 112x112 = 25KB，DE 输出框 88x88 = 46KB，合计约 71KB。
 *
 * 画布必须来自 PSRAM：无 PSRAM（NOR_PSRAM_EN=0）时下列接口全部返回失败。
 *-------------------------------------------------------------------------*/

/**
 * @brief  申请合成画布
 * @param  w 逻辑宽（像素）；90/270° 方向时实际缓冲宽高互换
 * @param  h 逻辑高（像素）
 * @param  x 画布左上角屏幕坐标 x
 * @param  y 画布左上角屏幕坐标 y
 * @return true = 成功；false = 无 PSRAM / 没设 PSRAM 模式 / 内存不足
 * @note   画布内存 = w*h*2 字节，另外还要一块 DE 输出框（out*out*6）。
 * @warning 画布必须来自 PSRAM：无 PSRAM 的构建里所有 canvas 接口都会失败。
 */

bool dsp_canvas_begin(u16 w, u16 h, s16 x, s16 y);

/**
 * @brief  释放画布
 * @note   与 dsp_canvas_begin() 成对；释放后 canvas 系列接口全部返回失败。
 */

void dsp_canvas_end(void);

/**
 * @brief  设画布背景色（dsp_canvas_clear() 清画布用的颜色）
 * @param  rgb565 颜色，RGB565
 * @note   与 dsp_set_bg() 是两套独立配置：这里是画布底图，那边是直绘铺底。
 */

void dsp_set_canvas_bg(u16 rgb565);

/**
 * @brief  查画布背景色
 * @return 当前画布背景色，RGB565
 */

u16 dsp_get_canvas_bg(void);

/**
 * @brief  用配置的画布背景色清屏
 * @note   合成多张图时每帧先调一次，否则上一帧的内容会留在画布上。
 */

void dsp_canvas_clear(void);

#if GUI_ENGINE_EN
/**
 * @brief  绑定芯海 GUI 的图像框（GUI 模式专用）
 * @param  picbox compo_picturebox_create() 出来的图像框；传 NULL = 解绑
 * @note   绑定后 dsp_canvas_flush() 不再直接写 SPI，而是调
 *         compo_picturebox_set_ram(picbox, 画布缓冲) 由 GUI 合成并推屏。
 *         画布内部已自带 8 字节 RAM 图像头（'P''A' | 0x0002 | 宽 | 高），
 *         所以 PSRAM 缓冲可以直接用。
 * @warning 没绑定时 dsp_canvas_flush() 会丢弃该帧并打印提示，不会静默抢屏；
 *          no_gui 构建（GUI_ENGINE_EN=0）没有这个接口。
 */

void dsp_canvas_bind_picturebox(compo_picturebox_t *picbox);
#endif

/**
 * @brief  把一张图合成进画布（不推屏，可多张叠加）
 * @param  pic     源图（ARGB8888，可来自 flash）
 * @param  angle   旋转角，0.1 度单位（0~3599）
 * @param  zoom_q8 缩放，Q8.8（256 = 1.0 倍）
 * @param  cx      图片中心屏幕坐标 x（未叠加 dsp_canvas_set_rotate 的角度）
 * @param  cy      图片中心屏幕坐标 y（未叠加 dsp_canvas_set_rotate 的角度）
 * @param  alpha   全局透明度 0~255
 * @param  blend   混合方式，见 GPU_BLEND_*
 * @return true = 成功；false = 画布未就绪 / 参数非法 / 内存不足
 * @note   不清底，所以先用 dsp_canvas_clear() 铺一次背景再逐张画，才能看出重叠效果。
 */

bool dsp_canvas_draw(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                     s16 cx, s16 cy, u8 alpha, u8 blend);

/**
 * @brief  把画布一次性推到 LCD（或交给绑定的图像框）
 * @note   合成完成后调一次；推的是整块画布，不是本次画的那张图。
 */

void dsp_canvas_flush(void);

/**
 * @brief  取画布缓冲给客户自己用（画控件、贴字、二次处理）
 * @param  buf 输出：画布缓冲（RGB565，行宽 = w）
 * @param  w   输出：画布宽（像素）
 * @param  h   输出：画布高（像素）
 * @param  x   输出：画布左上角屏幕坐标 x
 * @param  y   输出：画布左上角屏幕坐标 y
 * @return true = 画布已就绪；false = 还没申请（先调 dsp_canvas_begin）
 * @note   改完缓冲再调 dsp_canvas_flush() 推屏；缓冲在 PSRAM 或 SRAM 里，CPU 可直接访问。
 * @warning 不能把这块缓冲交给 DE/SPI 硬件——硬件只能访问 SRAM，内部分块暂存那套
 *          逻辑客户自己用时要遵守。
 */

bool dsp_canvas_get(u16 **buf, u16 *w, u16 *h, s16 *x, s16 *y);

/**
 * @brief  设画布渲染旋转角：让画布内容整体绕中心转（不搬动画布内存）
 * @param  deg 旋转角度（顺时针），0~359，超出自动 %360；0 = 不旋转
 * @note   角度叠加进 DE 渲染矩阵，之后每次 dsp_canvas_draw() 画出的内容都跟着转；
 *         画布缓冲与推屏路径完全不变，也不需要整帧临时缓冲。
 *         dsp_canvas_draw() 的 (cx, cy) 仍按未旋转画布的坐标给，内部自动换算。
 * @warning dsp_canvas_flush() / dsp_canvas_get() 的尺寸与位置语义不受它影响。
 */

void dsp_canvas_set_rotate(u16 deg);

/**
 * @brief  查画布当前的渲染旋转角
 * @return 角度（度，0~359）
 */

u16 dsp_canvas_get_rotate(void);

/**
 * @brief  设屏幕硬件旋转角（整幅换方向），让横屏设计的 UI 原样显示在竖屏上
 * @param  deg 屏幕物理旋转角，只认 0/90/180/270/360（内部按 %360 归一）
 * @return true = 已生效；false = 不是 90° 整数倍，或运行时重开画布缓冲失败
 * @note   dsp_canvas_begin(800, 480) 在 90/270° 时实际开 480x800 的物理缓冲（宽高互换、
 *         字节数不变），0/180° 保持 800x480；上层仍按 800x480 逻辑坐标画，
 *         内部做角点对齐映射（1:1、不裁边），图片角度自动叠加 90/180/270°。
 * @note   begin 之前调用 = 只记方向、begin 时生效；画布已开后再调也支持：同组切换
 *         （0<->180、90<->270）只换映射方向，跨组切换按原逻辑宽高/位置原地重开缓冲。
 * @warning 跨组切换会重开缓冲，旧内容作废（画布本来每帧清屏，影响不大）。
 */

bool dsp_canvas_set_orient(u16 deg);

/**
 * @brief  查当前的屏幕硬件旋转角
 * @return 角度（度，0/90/180/270）
 */

u16 dsp_canvas_get_orient(void);

/**
 * @brief  查画布的逻辑宽高（即 begin 传入的值）
 * @param  w 输出：逻辑宽
 * @param  h 输出：逻辑高
 * @return true = 已就绪；false = 画布未 begin（此时输出的值无意义）
 * @note   orient 为 0/180 时逻辑宽高等于物理宽高；90/270 时两者互换。
 */

bool dsp_canvas_get_log(u16 *w, u16 *h);

/**
 * @brief  大图分块合成——源图或渲染结果都可以超过 SRAM 容量
 * @param  pic     源图（ARGB8888，可来自 flash）
 * @param  angle   旋转角，0.1 度单位
 * @param  zoom_q8 缩放，Q8.8
 * @param  cx      图片中心屏幕坐标 x
 * @param  cy      图片中心屏幕坐标 y
 * @param  alpha   全局透明度 0~255
 * @param  blend   混合方式，见 GPU_BLEND_*
 * @return true = 成功；false = 画布未就绪 / 参数非法 / 内存不足
 * @note   硬件约束是 DE 只能访问 SRAM，所以内部按「目标块」分块：反算源区域 → 拷到
 *         SRAM → DE 渲染 → 混叠回画布；目标工作块不超过 64x64，源区域超过 SRAM 暂存
 *         容量时继续二分目标块。dsp_canvas_draw() 与本接口共用同一暂存路径。
 * @warning 源图、画布必须能放进选定的堆，源图及缩放后宽高须 <= 32767，画布外内容按
 *          可见区域裁剪；分块会降帧率，真机效果须单独验证。
 */

bool dsp_canvas_draw_big(const dsp_pic_t *pic, s16 angle, u16 zoom_q8,
                         s16 cx, s16 cy, u8 alpha, u8 blend);

/*---------------------------------------------------------------------------
 * 调试 / 自测
 *-------------------------------------------------------------------------*/

/**
 * @brief  切换 PSRAM 与 SRAM 之间的搬运方式（调试/自测用）
 * @param  en true = 走 GPDMA1 的 2D 拷贝（默认，CPU 只等不搬）；
 *            false = 逐行 CPU memcpy（老实现，便于对比验证）
 * @note   分块渲染里源图块、画布读、画布写共 3 处要在 PSRAM 与 SRAM 之间搬数据，
 *         两种方式的渲染结果必须逐字节一致，可以用它做 A/B 自测。
 */

void dsp_set_dma_copy_en(bool en);

/**
 * @brief  打印并清零分块渲染的耗时拆解
 * @param  frames 统计期间画了多少帧（用于算平均）
 * @note   只在 DSP_PROFILE_EN=1 时有数据，关掉时直接返回什么都不做。
 */

void dsp_prof_dump(u32 frames);

#endif // GUI_USE_DE_API

#endif // _DSP_DRAW_H
