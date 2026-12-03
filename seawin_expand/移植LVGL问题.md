# LVGL 8.3 移植问题记录（CS32S123 / watch320）

> 目标：用 LVGL 8.3 完全替代 SDK 自带 GUI（libgui），阶段 1 不启用 PSRAM，先把画面跑通。
> 记录时间：2026-11-17

---

## 一、当前状态

| 项目 | 状态 |
|---|---|
| LVGL 8.3 编译 | 通过（110 个源文件编译成 `liblvgl.a`） |
| 工程链接 | 通过（355 个工程源文件 + liblvgl.a） |
| 屏幕点亮 | 正常，能看到 LVGL 界面 |
| 触摸 | 正常（轮询 `ctp_get_cur_point`） |
| GPU 初始化 | 保留（只跳过 libgui 软件层初始化） |
| 局部刷新 | 可用（flush 时按区域宽度设置 LCDSTRD） |
| 单像素显示 | 正常（静态测试红/绿/蓝单点各 1px，无彩边） |
| **白色/黑白高对比边缘红绿彩边** | **未解决**（4bit 数据移位是错误修法，已否掉，详见问题 5） |
| PSRAM | 未启用（阶段 2） |
| 旧页面迁移 | 未开始（当前只有 LVGL demo 页） |

---

## 二、已完成的移植结构

### 1. 新增文件

```
seawin_expand/lvgl_port/
├─ lv_conf.h            # LVGL 配置（16bit、48KB 堆、部分刷新、perf monitor）
├─ lvgl_port_cfg.h      # 移植层开关（分辨率、缓冲行数、诊断开关）
├─ lv_port_disp.c/.h    # 显示：flush -> lcd_drv_set_window/tft_spi_send
├─ lv_port_indev.c/.h   # 触摸：轮询 ctp_*
├─ lvgl_port_ui.c/.h    # lv_init、示例界面、tick/process、suspend/resume、TE 通知
├─ lvgl_sdk.c           # SDK 侧主循环：func_process() + LVGL + LCDSTRD 设置
├─ lvgl_build.ps1/.bat  # LVGL 增量编译脚本
└─ out/liblvgl.a        # 预编译库
```

### 2. SDK 侧改动（很少，均为条件编译）

| 文件 | 改动 |
|---|---|
| `projects/watch320/config.h` | 新增 `LVGL_EN`；为省 RAM 暂时关闭 `VIDEO_PLAY_EN`/`PHOTO_VIEW_EN` |
| `projects/watch320/main.c` | `LVGL_EN` 时调用 `lvgl_app_run()` 取代 `func_run()` |
| `projects/watch320/functions/func.c` | `compo_update/gui_process`、BT OTA 旧 UI 调用加条件编译 |
| `platform/gui/gui.c` | GPU 初始化保留；`gui_sw_init()` 在 LVGL 下直接返回；`gui_sleep/wakeup` 挂起/恢复 LVGL |
| `platform/gui/tft/tft.c` | TE 中断在 LVGL 下不再调用旧 GUI 的 `os_gui_draw()`；调用 `lvgl_port_te_notify()` |
| `projects/watch320/functions/func_gif.c` | `VIDEO_PLAY_EN` 关闭时不引用 `disp_buf`，GIF 入口直接回表盘 |
| `projects/watch320/app.cbp` | 加 include、4 个移植源文件、`liblvgl`、预编译命令 |

### 3. 关键配置项

`seawin_expand/lvgl_port/lvgl_port_cfg.h`

| 宏 | 当前值 | 说明 |
|---|---|---|
| `LVGL_USE_PSRAM` | 0 | 0=内部 SRAM 部分刷新；1=PSRAM 整屏双缓冲 |
| `LVGL_DRAW_BUF_LINES` | 24 | 部分刷新缓冲行数（360×24×2B×2 块 ≈ 34.5KB；32 行会让 `.disp` 溢出） |
| `LVGL_FORCE_FULL_WIDTH` | 1 | 任何脏区域都整屏重绘（规避局部推屏错行） |
| `LVGL_FLUSH_LINES` | 9 | 单次 `tft_spi_send` 行数，与 SDK `GUI_LINES_CNT` 一致 |
| `LVGL_TE_SYNC` | 0 | 推屏前等 TE（防撕裂，当前关闭） |
| `LVGL_QSPI_LANES` | 4 | RAMWR 数据线宽：4=`0x32`、2=`0xA2`、1=`0x02` |

> 2026-11-17 收尾时已清理所有临时调试开关：`LVGL_TEST_PATTERN`、`LVGL_STATIC_TEST`、`LVGL_STATIC_TEST_STREAM`、`LVGL_DATA_BIT_SHIFT`、`LVGL_RAMWR_USE_SDK` 全部删除（含 `lv_port_disp.c` 的静态图案/位移函数、`lvgl_sdk.c` 的 STATIC 分支）。历史结论见问题 5。

`projects/watch320/config.h`

| 宏 | 当前值 | 说明 |
|---|---|---|
| `LVGL_EN` | **0** | 当前为对比原生 GUI 暂时关闭；改 1 启用 LVGL |
| `VIDEO_PLAY_EN` | 0 | 为 LVGL 省 SRAM，暂时关闭 |
| `PHOTO_VIEW_EN` | 0 | 同上 |

---

## 三、问题清单

### 问题 1：开机 halt 8001（TE 中断里执行 Flash 代码）

**现象**

```
tft_360_jd9855_init 之后
<<< Halt >>>: 8001
ERR: 1, EPC: 0
```

调用栈：`main → bsp_sys_init → gui_init → tft_init → tft_360_jd9855_init → delay_ms`

**定位过程**

- 崩溃发生在延时期间，说明是中断打断后出错；
- `addr2line` 解析出的栈没有 ISR 帧，但时间点正好是 TE 中断开启之后；
- 反汇编确认：我在 TE 中断里新增的 `lvgl_port_te_notify()` 被链接到 **Flash（0x1001ae58）**；
- SDK 把 `tft_te_isr` 放在 `.com_text.tft_spi`（RAM），因为**中断里不能从 Flash 取指**。

**根因**

ISR 中调用了 Flash 里的函数 → CPU_ERR。

**修复**

```c
/* TE 中断里调用，必须放在 RAM(.com_text)，不能从 Flash 取指 */
__attribute__((section(".com_text.lvgl_te")))
void lvgl_port_te_notify(void)
{
    s_te_count++;
}
```

链接后地址：`0x00021778`（RAM，与 `tft_te_isr` 的 `0x21226` 同区域）。

**经验**

> 所有会被中断调用的函数（包括 LVGL 相关的通知函数）都必须显式放到 `.com_text`，否则表现为随机的 halt 8001。

---

### 问题 2：画面变化时花屏（局部刷新错行）

**现象**

- 开机第一帧正常；
- 1s 后 uptime 更新，文字区域花掉；
- 点击按钮，按钮区域花掉。

**定位过程**

- 反汇编 `libplatform` 的 `tft_spi_send`：它只设置窗口地址和尺寸，**不设置行步长**；
- 行步长 `LCDSTRD` 在 QSPI 初始化时固定写成 `GUI_SCREEN_WIDTH * 2`（见 `platform/gui/tft/tft_drv.c`）；
- SDK 原 GUI 一直按**整行宽度 360** 推屏；
- LVGL 一开始按小区域（比如 120×20）推屏，2D DMA 从第二行开始按 360 取数 → 错行 → 花屏。

**修复（两版）**

1. 第一版：任何区域脏了就整屏重绘（`LVGL_FORCE_FULL_WIDTH = 1`），推屏永远是整行宽度；
2. 第二版：flush 时**按刷新区域宽度临时设置 LCDSTRD**，推完恢复 360，实现真正的局部刷新：

```c
lvgl_port_set_lcd_stride(w);      // LCDSTRD = 区域宽度 * 2
... 推屏 ...
lvgl_port_set_lcd_stride(360);    // 恢复整屏步长
```

**状态**：已解决（配合下面问题 3）。

**经验**

> `tft_spi_send(buf, w, h)` 的行步长是外部寄存器决定的，传任意宽度之前必须同步改 `LCDSTRD`。

---

### 问题 3：推屏 DMA 是否等待不确定

**现象**

- 推屏后立即下一帧，存在覆盖缓冲区的风险。

**定位过程**

- 反汇编 `tft_spi_send`：是否等待取决于全局 `share_tft[0]`；
- `share_tft[0] == 0`：函数内部等待 DMA 完成；
- `share_tft[0] != 0`：直接返回，需要调用方自己轮询 `tft_spi_wait_end()`。

**修复**

```c
if (share_tft[0] != 0) {          // 异步模式，先清残留标志
    (void)tft_spi_wait_end();
}
...
tft_spi_send(...);
if (share_tft[0] != 0) {          // 轮询等待本次 DMA
    while (!tft_spi_wait_end() && --guard) {}
}
```

**状态**：已处理（两种模式都覆盖）。

---

### 问题 4：误判为字节序问题（LV_COLOR_16_SWAP）

**现象**

- 白色文字边缘发虚、边缘五颜六色。

**尝试**

- 把 `LV_COLOR_16_SWAP` 改为 1；
- 结果：白色字边缘没有改善，反而**蓝色控件变成黄色**（R/B 通道错乱）。

**结论**

- `LV_COLOR_16_SWAP` 必须为 **0**；
- 彩边不是字节序问题。

**状态**：已改回 0。

---

### 问题 5：白色文字边缘红绿彩边（**未解决**）

**现象**

- 纯色区域（蓝色按钮、滑块、背景）颜色正常；
- 白色文字边缘发虚，整条边缘呈彩虹状：**左侧偏红、右侧偏绿**；
- 文字主体是白的。

**已排除的原因（第一轮）**

| 怀疑点 | 验证方法 | 结果 |
|---|---|---|
| 字节序 | `LV_COLOR_16_SWAP=1` | 蓝色变黄，错误 → 排除 |
| 字体抗锯齿（4bpp 灰阶边缘） | 增加 1bpp 字体 `lv_font_unscii_8` 对比 | 1bpp 同样有彩边 → 排除 |
| 单次发送行数过多 | 改成 9 行一块（与 `GUI_LINES_CNT` 一致） | 无变化 → 排除 |
| 缓冲区所在 RAM 类型 | 绘制缓冲从 `.bss` 搬到 `.disp`（0x8xxxx） | 无变化 → 排除 |
| LVGL 渲染内容 | 左半边直接填 **纯 0xFFFF/0x0000** 的 32px 黑白条纹，绕过渲染 | 条纹边缘同样左红右绿 → 排除 LVGL |

**已排除的原因（第二轮，2026-11-17 下午）**

| 怀疑点 | 验证方法 | 结果 |
|---|---|---|
| `tft_spi_send` vs `tft_spi_send_all` | 反汇编两者实现，并改用 `send_all` + 手动等待 | 两者只差“是否等待”，无变化 → 排除 |
| QSPI 时钟频率 | 20MHz / 41MHz 对比 | 与现象无关 → 排除 |
| 每 9 行重新开窗 + 重新发 RAMWR | 修改 flush | 无变化 → 排除 |
| 整帧只发一次 RAMWR、后续连续 DMA | 修改 flush | 无变化 → 排除 |
| 数据整体后移 1 字节（补 0 + 对齐 scratch） | `memcpy` 到对齐缓冲再发 | 无改善，红边反而变宽 → 排除 |
| 数据整体前移 1 字节（丢首字节） | `memcpy(src+1)` 到对齐缓冲再发 | 无变化 → 排除 |
| 命令后补 1 字节 dummy | `tft_write_cmd32` 地址后补 1 字节 | 左右红绿**互换** → 说明命令→数据边界确实影响相位，但不是正确修法 |
| D-cache 未回写 | 推屏前 `dcache_writeback_region()` | 无变化 → 排除 |
| `LCDSPICON` 缺 BIT(16) | 补齐为 `0x1020d`，与原生 GPU 通路一致 | 无变化 → 排除 |
| 4 线数据相位 | 改用 2 线 `0xA2`（`lvgl_port_ramwr_start(2)`） | 无区别 → 排除 4 线专有问题 |
| 面板 gamma / 白点显示 | 原生 GUI 显示纯白正常 | 排除面板 gamma |

**决定性现象（第二轮）**

静态测试（完全绕过 LVGL，直接填缓冲 + 推屏）在 y=180 一行画 3 个孤立单像素：

| 像素 | 写入值 | 实际显示 |
|---|---|---|
| 点 1 (x=120) | `0x1111`（低亮度、偏蓝） | 1px 单点，正常 |
| 点 2 (x=180) | `0x5555`（低亮度、偏绿） | 1px 单点，正常 |
| 点 3 (x=240) | `0x9999`（低亮度、偏红/紫） | 1px 单点，正常 |

结论：

- **数据传输是精确的**。如果真有“1 字节（半像素）错位”，这 3 个值会被拆成完全不同的两个像素（`0x1111` → `0x0011` + `0x1100`），不可能每个点都还是 1px 且颜色符合预期；
- 因此之前怀疑的“半像素相位/字节错位”假设**不成立**（补字节/移数据无效也与这一点吻合）；
- 彩边只出现在 **`0xFFFF` 纯白 / 黑白高对比边界**，而不是任意颜色边界。

**第三轮结果（2026-11-17 晚，静态测试图案）**

| 观察对象 | 写入值 | 实际显示 |
|---|---|---|
| 单点 ×4 (y=180) | `0xFFFF`/`0xFFFE`/`0xF7FF`/`0xFFDF` | **全部有彩边** |
| 白块 16×16 (y=60~75) | `0xFFFF` | 边缘彩边 |
| 红/绿/蓝块 16×16 | `0xF800`/`0x07E0`/`0x001F` | **边缘干净** |
| 1px 白竖线 (x=300) | `0xFFFF` | **劈成两根：一根红 + 一根彩** |

推论：

- "只有全 1 的 `0xFFFF` 触发"假设被否：近白值（`0xFFFE` 等）同样触发；
- 位级错位（字节/nibble 移位）基本排除：若有移位，红色块 `0xF800` 边缘必被混入黑 nibble 出现异色线，实际干净；
- 单通道满幅跳变无彩边，只有多通道叠加的白/近白触发 → 白色的 R/G/B 通道在空间上被拆到了不同列（单色块"干净"实为整块均匀平移不可见）；
- 剩余假设：
  - A. GRAM 实际内容与发出不一致（推屏通路对多通道高幅内容有某种变换）→ **0x2E RAMRD 读回验证**；
  - B. 面板子像素特性，原生 GUI 从未用 1px 纯白细线考验过 → 原生对照实验必须补上。

**当前诊断手段**

- `LVGL_STATIC_TEST = 1`：不跑 LVGL，直接推静态图案（第三轮图案：y=180 四个孤立单像素 `0xFFFF`/`0xFFFE`/`0xF7FF`/`0xFFDF`；y=60~75 白/红/绿/蓝 16×16 色块；x=300 一条 1px 宽白竖线）；
- `LVGL_TEST_PATTERN = 1`：左半边 32px 黑白条纹，右侧保留 LVGL 内容；
- `LVGL_QSPI_LANES`：可切换 RAMWR 数据线宽（1/2/4 线）；
- 串口打印 `LCDCON/SPICON/STRD/ADR/SIZE/CMD/VPP/HPP`，以及原生 GPU 缓冲字节。

 **第四轮（2026-11-17 晚）：GRAM 读回 + 显微镜原生对照**

GRAM 读回（`0x0B` QSPI 读格式 + `0x2E` RAMRD）：

```
GRAM white-block x=40 y=60 w=16: 00 00 ... （全 0）
GRAM red-block  x=100 y=60 w=16: 00 00 00 00 fe 00 ... （只有一个孤立 fe）
GRAM dot-row    x=36 y=180 w=8: 00 00 ... （全 0）
GRAM white-line x=297 y=65 w=8: 00 00 ... （全 0）
```

结论：**RAMRD 这条路不通**，读不到 GRAM 真实内容（dummy 周期/读模式不对），该组数据无证据价值，代码已删除。

显微镜对照（用户实测）：**原生白块边缘干净，LVGL/静态测试白块有明显彩边**。

这条证据很关键，推翻了"面板特性"结论：

- 同一面板、同一组寄存器（`LCDCON`/`LCDSPICON`/`LCDSTRD` 完全一致）、同一份 RGB565 数据，不可能一个干净一个脏；
- `tft_write_cmd32(0x2C)` 与自定义 `lvgl_port_ramwr_start(4)` 逐位对比后确认完全相同 → RAMWR 帧相位也不是差异点；
- 因此差异只能来自"我们推的数据在面板上被处理的方式"或"推屏节奏"，而不是面板本身。

**第四轮图案（用于区分机制）**

| 区域 | 内容 | 判读 |
|---|---|---|
| A 区 y=60~119 | 黑底白竖线，宽 1px / 2px / 3px（x=60/80/100） | 宽度增大后彩边是否消失/占比下降 |
| B 区 y=140~199 | 白底（x=60~139）里叠 1px **黑**竖线（x=100） | **黑线也被劈开 → 空间拆分；黑线干净 → 亮像素溢出/泄漏** |
| C 区 y=250 | 4 个孤立单像素 `0xFFFF`/`0xFFFE`/`0xF7FF`/`0xFFDF` | 复核近白单点 |

B 区是这一轮的核心：它是 A 区的反相版本。如果"拆分"是几何/相位性质，黑线在白底上必然也被劈开；如果只有"亮像素"出问题，黑线会干净。

**第四轮结果：黑线也被劈成两条**

这一刀把"亮像素溢出/泄漏"彻底排除，确认是**几何性、亚像素级的拆分**（数据流本身错位不足一个像素）。

按 **4 线 QSPI 数据段相差 1 nibble（4bit = 1/4 像素）** 推算：

| 输入 | 输出像素 | 看到的 |
|---|---|---|
| 黑底 1px 白线 `00 00 00 · FF FF · 00 00` | `0000` `FF0F`(黄) `00F0`(暗蓝) | 一根黄 + 一根暗蓝 |
| 白底 1px 黑线 `FF FF FF · 00 00 · FF FF` | `FFF0`(淡黄) `0FFF`(淡青) `FFFF` | 一根淡黄 + 一根淡青 |

两种极性都"一分二"，且**均匀区域完全不受影响**，与观察一致。

同时这也解释了旧的记录"命令后补 1 字节 dummy → 左右红绿互换"：1 字节 = 2 nibble，残差从 −1 变 +1 正好互换。**此前所有实验只试过 ±1 字节（2 nibble）的整数倍，从未试过 ±1 nibble，所以残差一直存在。**

**第五轮验证：`LVGL_DATA_BIT_SHIFT`（已验证，结论为"无效修法"）**

推屏前把整段像素流按位平移（`lv_port_disp.c` 的 `lcd_bit_shift_buf()`）：

| 值 | 含义 |
|---|---|
| 0 | 不平移（**当前值**） |
| `4` | 左移 4bit |
| `-4` | 右移 4bit |

**实测结果**：`4` 让黑白边缘看起来干净了，但界面里其它颜色全部错乱。原因是 4bit 移位会把 `00 F8`（纯红）变成 `0F 80`（暗品红）——只有"两个字节相同"的黑白不受影响。

结论：**该假说与修法都作废**。真实相位偏移应当是线性可逆变换，正确定向的移位不会破坏彩色。已改回 0。

顺带修正：`disp_flush()` 里 `dcache_writeback_region()` 原本在 `fill_test_pattern()` **之前**执行，属于顺序错误（诊断图案可能没被回写），已改为所有 CPU 写之后再回写。

**下一步待验证**

1. ~~静态测试画 `0xFFFF` / `0xFFFE` / `0xF7FF` / `0xFFDF` 单点~~ → 已完成，四个点**全部有彩边**，与"全 1"无关；
2. ~~静态测试画"白块 + 红块 + 绿块 + 蓝块"~~ → 已完成，**只有白块出彩边**，红/绿/蓝块干净；
3. ~~GRAM 读回~~ → 已完成，**读不出有效数据**，此路作废；
4. ~~原生 GUI 对照~~ → 已完成（显微镜），**原生白块边缘干净**，排除"面板特性"；
5. （**进行中**）第四轮图案：A 区宽度扫描 + **B 区白底黑线**，区分"空间拆分"与"亮像素溢出"；
6. （**进行中**）`LVGL_STATIC_TEST_STREAM`：改成每帧 TE 同步重推，验证是否与推屏节奏有关；
7. dump 原生 GPU 缓冲里白块边缘的字节，确认原生白也是 `0xFFFF`（若原生白不是全 1，前面对照就不同源）；
8. 检查面板是否开启了 white/contrast enhance、sharpen、dithering、sub-pixel 等寄存器项。

**阶段性结论（2026-11-17，含一次误判）**

曾经认为根因是"QSPI 数据段比面板预期晚 1 个 nibble"，并用 `LVGL_DATA_BIT_SHIFT = 4` 在前端把像素流左移 4bit 规避，静态测试图案（只有黑白）看起来完全正常。

**但这个修法是错的，已否掉**：

- 白 `FF FF`、黑 `00 00` 两个字节相同，4bit 移位对它们**没有任何影响**，所以黑白区域必然"看起来正常"；
- 其它颜色两个字节不同，例如纯红 `0xF800` 存成 `00 F8`，左移 4bit 后变成 `0F 80`，即 `0x800F`（暗品红）——所有彩色都会错乱；
- 实机验证：纯白正常了，但界面里其它颜色全部错乱。

教训：**诊断图案必须包含非黑白色块**，否则任何"字节级/位级移位"类改动都会被误判为有效。

当前 `LVGL_DATA_BIT_SHIFT` 已改回 **0**（彩色正确），彩边问题仍然存在。

**已确认的事实（仍然有效）**

| 事实 | 依据 |
|---|---|
| 寄存器 `LCDCON/LCDSPICON/LCDSTRD` 与原生一致 | 串口打印对比 |
| RAMWR 帧格式（`0x32`）与 `tft_write_cmd32` 逐位相同 | 代码比对 |
| 换成原生 DDR `0x72` 帧格式后彩边依旧 | `LVGL_RAMWR_USE_SDK = 1` 实测 |
| 数据无整字节/半像素偏移 | 3 个孤立单点各是 1px 正确色 |
| 单通道色块边缘干净，白块边缘脏 | 静态测试第三轮 |
| **白底 1px 黑线也被劈成两条** | 静态测试第四轮（决定性） |
| 原生 GUI 同位置白块干净（显微镜） | 用户实测 |
| GRAM 读回（`0x0B`+`0x2E` RAMRD）读不出有效数据 | 全 0，此路不通 |

**修正后的方向**

"黑线也被劈开"说明是几何性拆分，但"4bit 移位修黑白却毁彩色"说明**它不是简单的数据流相位偏移**（真实的相位偏移是正确的线性变换，移位方向对的话彩色也应当正确）。

下一步应优先验证：
1. ~~用**含彩色**的静态图案复核~~ → 已完成：同尺寸 16×16 白/红/绿/蓝块并排，**只有白块边缘脏**，红/绿/蓝块全部干净；
2. 据此，B 区"白底黑线被劈成两条"应重新表述为：**白色向黑线两侧渗入并带色偏**，而不是黑线本身被拆分；
3. 于是触发条件收敛为：**多个通道同时接近满幅**（单通道满幅不触发）；
4. （进行中）第六轮：用"白 / 黄(R+G) / 品红(R+B) / 青(G+B) / 灰(三通道 50%)"五个同尺寸色块，区分是"需要三通道同时满幅"还是"只需满幅"；
5. ~~连续刷新验证~~ → 已完成（`LVGL_STATIC_TEST_STREAM = 1`，每帧 TE 同步重推）：**彩边依旧**，"无 GRAM / 必须连续刷新"假说否掉；
6. 第六轮已观察到的部分结果：**白脏、黄（R+G 满）也脏**；红/绿/蓝干净。还缺品红（R+B）、青（G+B）、灰（三通道 50%）的状态；
7. 若品红/青/灰都干净，则触发条件是"**R 与 G 同时接近满幅**"（这两者恰好都落在 RGB565 的高字节里），指向高字节的位级/采样问题，而不是通道幅值问题；
8. 若确认与满幅电流相关，可试降低 QSPI 时钟（`tft_360_jd9855.c` 的 `speed1_mhz/speed2_mhz`，当前 20）或查 IO 驱动强度。

**残留代价**

- 当前 `LVGL_DATA_BIT_SHIFT = 0`，没有额外开销；
- `lcd_bit_shift_buf()` 保留但编译期被裁掉（`#if (LVGL_DATA_BIT_SHIFT != 0)`），不影响性能。

**原生 GUI 为什么没有这个问题（关键发现）**

`config_extra.h` 里 `MSPI_DDR_MODE_EN = 1`，所以原生的 `tft_write_data_start()` 不走 `0x32`，而是走 DDR 帧格式：

```c
//0x72: CMD:8bit 1line sdr, ADDR: 24bit 1line ddr, DATA：nbit 4line ddr
tft_spi_sendbyte(0x72);                     // 命令：1 线 SDR
LCDSPICON |= BIT(27);                       // 打开 DDR
tft_spi_sendbyte(0x00); ...cmd... 0x00;     // 地址：1 线 DDR
LCDSPICON = ... | (0x3<<2) | BIT(9);        // 数据：4 线 DDR（BIT27 整帧保持）
```

对比：

| 阶段 | 原生（`0x72`） | 原实现（`0x32`） |
|---|---|---|
| 命令 | 1 线 SDR | 1 线 SDR |
| 地址 | **1 线 DDR**（`BIT(27)` 开） | 1 线 SDR |
| 数据 | **4 线 DDR** | 4 线 SDR |

DDR 双沿传输，一个时钟传 8bit；SDR 只传 4bit。两者"数据段从第几个时钟起算"差一拍 → 就是那 1 个 nibble。

旁证：`tft_write_end()` 在 `MSPI_DDR_MODE_EN` 下会 `LCDSPICON &= ~BIT(27)`，说明 DDR 是**按帧**开关的，原生整帧数据段都是 DDR。

**实测结果：换 DDR 帧格式无效**

加开关 `LVGL_RAMWR_USE_SDK`，把推屏改成完全调用原生 API（`tft_frame_start()` → `tft_write_data_start()` → `tft_write_cmd72(0x2C)`），同时把 `LVGL_DATA_BIT_SHIFT` 置 0：

- 结果：**彩边依旧**。

这条否掉了一个假设，但同时给出一个有价值的信息：

- 相位差**不在命令/地址段**，否则改成 DDR（地址段时钟数从 24 变 12）必然改变表现；
- 相位差在 **4 线数据段本身**，也就是 `tft_spi_send_all` 启动 DMA 的那一拍——无论前面怎么发命令，数据段起拍永远偏移 1 个 nibble。

因此 `LVGL_RAMWR_USE_SDK` 回到 0，`LVGL_DATA_BIT_SHIFT` 回到 4（唯一实测有效的组合）。

**仍然保留的两个"真·硬件"可能性**

1. 原生 GUI 的推屏函数在 libgui 内部，和我们用的 `tft_spi_send_all` 不是同一个实现（我们只能通过寄存器行为间接观察）。若拿到原厂确认的等效接口，可直接替换；
2. 阶段 2 的整帧单次 DMA（一次 259200B，对齐 BK 的做法）：数据段起拍只发生 1 次，若届时无需补偿即可干净，说明偏移是"每次 DMA 起拍各偏一次"造成的，那时可以彻底去掉数据移位。

**对照 BK7258（同一颗 JD9855）**

`seawin_desktop_knob` 里 `components/bk_peripheral/src/lcd/qspi/lcd_qspi_jd9855.c`：

```c
static uint8_t jd9855_cmd[4] = {0x32, 0x00, 0x2C, 0x00};   // 与 CS32 完全一致
.clk = LCD_QSPI_53M,
.refresh_method = LCD_QSPI_REFRESH_BY_FRAME,
.line_len  = 360 * 2,          // 一行 720B
.frame_len = 360 * 2 * 360,    // 一整帧 259200B
```

`components/display_service/src/lcd_qspi_display_service.c`：

```c
if (hooch_lcd_te_wait_before_send) hooch_lcd_te_wait_before_send();   // 等 TE
bk_lcd_qspi_send_data(LCD_QSPI_ID, qspi_device, g_lcd_qspi_imag_addr,
                      qspi_device->qspi->frame_len);                  // 整帧一次发完
```

差异点：

| 项 | BK7258 | CS32（LVGL 路径） |
|---|---|---|
| 命令段 | 与 4 字节 `cmd` 一起交给 LCD 控制器，由**硬件**衔接 1 线→4 线 | 软件 `tft_spi_sendbyte` 逐字节拼 |
| 数据段 | 整帧 259200B **一次 DMA** | 9 行一块，**40 次 DMA**/帧 |
| 节奏 | 专用任务 + TE 同步，每帧刷新 | 有脏区域才推 |

推断：BK 的命令→数据切换由硬件按固定时钟数生成，不存在"软件交接差一拍"；CS32 是软件拼命令再分块 DMA，1 线→4 线的交接就是那 1 个 nibble 的来源，且每块都偏同样多，所以整体补偿 4bit 就能一次修好。

另外 BK 该文件注释写着 `jd9855 screen without display ram, and need to send data continuously`——**若本模块也是无 GRAM 屏，则"推一次就停"的用法本身不成立**。但从实测看（单次推屏后画面能稳定保持、可拍照判读）本模块是有帧缓存的，BK 那句注释应针对他们自己的模组，不宜直接照搬。

**阶段 2 可验证的替代方案**：等 PSRAM 整屏双缓冲落地后，试一次"整帧单次 DMA + TE 同步"（对齐 BK 的做法），把 `LVGL_DATA_BIT_SHIFT` 置 0 复测；若彩边不出现，说明补偿可以省掉，顺带省掉每帧的移位开销。

**注意**

- ~~诊断完成后必须把 `LVGL_TEST_PATTERN`、`LVGL_STATIC_TEST` 改回 0~~ → 已改回 0；
- ~~诊断图案覆盖屏幕，不能作为最终状态~~ → 已清理。

---

### 问题 6：`func_gif.c` 链接失败（undefined reference to `disp_buf`）

**现象**

```
func_gif.c:(.text.func_gif_enter+0x22): undefined reference to `disp_buf'
```

**原因**

- `disp_buf` 定义在 `platform/bsp/bsp_video/bsp_video_play.c`，整个文件被 `#if VIDEO_PLAY_EN` 包住；
- `func_gif.c` 无条件 `extern u8 disp_buf[]`；
- 为 LVGL 省 RAM 关掉 `VIDEO_PLAY_EN` 后，定义消失。

**修复**

`func_gif.c` 加条件编译：

- `VIDEO_PLAY_EN == 0` 时不引用 `disp_buf` / `gif_ibuf`；
- `func_gif_enter()` 直接 `func_cb.sta = FUNC_CLOCK`；
- `func_gif_form_create()` 返回空窗体；
- `func_gif_exit()` 空实现。

**状态**：已解决，全量编译链接通过。

---

### 问题 7：改 config.h 后增量编译混用旧对象

**现象**

- 在 IDE 里改完 `LVGL_EN` / `VIDEO_PLAY_EN` 后编译，出现莫名其妙的 undefined reference；
- 用独立脚本做"全量"编译却可以通过（脚本按时间戳跳过对象，实际也混用了旧对象）。

**原因**

- Code::Blocks 增量编译**不跟踪头文件依赖**，`config.h` 变化后大量 `.o` 没有重编，配置不一致。

**处理**

> **每次修改 `config.h`（尤其是 `LVGL_EN`、`VIDEO_PLAY_EN`、`PHOTO_VIEW_EN`、PSRAM 相关宏）后，必须 Clean + Rebuild。**

---

### 问题 8：原生 GUI 的像素其实不是 CPU 推的（重要发现）

**背景**

一直把“原生 GUI 白色显示正常”当作“`tft_spi_send` 这条路径已被验证”。实际并非如此。

**证据**

- `platform/gui/gui.c` 中 `gui_flush_lcd_buff_get/gui_lcd_width/gui_lcd_height` 被 `#if GUI_SPU_PSRAM` 包住，而 `config.h` 里 `GUI_SPU_PSRAM 0`；
- 强符号没有参与编译，链接到 `libplatform` 的**弱默认实现**，反汇编确认直接 `return 0`；
- 于是 `os_gui_flush_lcd()` 每帧拿到的 buffer 是 `NULL`，直接返回，**不会调用 `tft_spi_send/tft_spi_send_all`**；
- 原生 UI 由 **GPU/DE 硬件通路**输出到面板。

**寄存器对比（同一块屏、同一份 LVGL demo 数据）**

| 寄存器 | 原生 GPU 通路 | CPU 推屏（LVGL） | 说明 |
|---|---|---|---|
| `LCDCON` | `0x80000001` | `0x80000001` | 一致 |
| `LCDSPICON` | `0x0001020d` | `0x0001020d`（补 BIT16 后） | 一致 |
| `LCDSTRD` | `0x000002d0` | `0x000002d0` | 一致 |
| `LCDSIZE` | `0x00080167`（360×9） | 360×9 / 360×24 | 都是分块推屏 |
| `LCDADR` | `0x82000` / `0x83950` 交替 | `0x8xxxx`（`.disp`） | 都是双缓冲 |
| `LCDCMD/LCDVPP/LCDHPP` | 0 | 0 | 都没用自动刷屏命令模式 |

**GPU 缓冲字节 dump**

原生表盘整屏红色时打印：

```
GUIBUF=00082000: 00 f8 00 f8 00 f8 00 f8 | ...
```

即 `0xF800` 的 **RGB565 小端**，与 LVGL 绘制缓冲格式完全一致。

**经验**

> 不能把“原生 GUI 显示正常”当作“CPU 推屏路径已被验证”。原生走 GPU/DE 硬件输出，和软件拼 QSPI 命令 + DMA 是两条不同的通路。

---

### 问题 9：`.disp` 区域溢出（链接失败）

**现象**

```
section `.disp' will not fit in region `disp'
region `disp' overflowed by 64 bytes
```

**原因**

`LVGL_DRAW_BUF_LINES` 从 32 行起，两块缓冲 `2 × 360×32×2B = 46KB`，加上诊断用的搬移缓冲后超出 `.disp`（64KB）。

**处理**

- `LVGL_DRAW_BUF_LINES` 改为 **24**（`2 × 360×24×2B ≈ 34.5KB`）；
- 诊断用的搬移缓冲已删除，不再额外占用。

**经验**

> 改绘制缓冲行数后要留意 `.disp` 上限；加临时缓冲时优先复用它，或临时降到 18 行。

---

### 问题 10：本轮新增的调试开关与手段

| 手段 | 位置 | 用途 |
|---|---|---|
| `LVGL_STATIC_TEST` | `lvgl_port_cfg.h` | 不跑 LVGL，直接推静态图案并死循环，隔离“推屏”与“渲染” |
| `LVGL_QSPI_LANES` | `lvgl_port_cfg.h` | RAMWR 用 1 线(`0x02`)/2 线(`0xA2`)/4 线(`0x32`)数据，验证线宽/相位 |
| `lvgl_port_ramwr_start()` | `lvgl_sdk.c` | 自定义 RAMWR：命令/地址 1 线，数据按指定线宽 |
| `lvgl_port_set_lcd_stride()` | `lvgl_sdk.c` | 局部推屏时设置 `LCDSTRD` |
| ~~GRAM 读回~~ | ~~`lvgl_sdk.c`~~ | 已试：`0x0B`+`0x2E` RAMRD 读回全 0，无效，代码已删除 |
| `LVGL_STATIC_TEST_STREAM` | `lvgl_port_cfg.h` | 1 = 每帧等 TE 重推（复刻原生节奏）；0 = 只推一次 |
| 串口寄存器打印 | `func_clock.c` | 每秒打印 `LCDCON/SPICON/STRD/ADR/SIZE/CMD/VPP/HPP` |
| GPU 缓冲字节打印 | `func_clock.c` + `gui.c` | 通过 `gui_lines_buf_get()` dump 原生 GPU 推屏缓冲前 16 字节，确认真实数据格式 |
| 原生对照图形 | `func_clock.c` | 原生表盘上画 80×80 方块、1px/4px 白竖线，与 LVGL 同屏对照 |

**注意**：这些调试代码/开关在问题定位完成后必须清理，`LVGL_TEST_PATTERN`、`LVGL_STATIC_TEST` 改回 0。

---

## 四、资源占用（阶段 1）

| 项 | 数值 |
|---|---|
| LVGL 堆 | 48KB（`work_mem_int`） |
| 绘制缓冲 | 2 × 360×24×2B ≈ 34.5KB，位于 `.disp`（64KB 区域） |
| LVGL 任务栈 | 8KB（内部 SRAM） |
| `liblvgl.a` | 110 个源文件 |
| 旧 GUI 关闭项 | `VIDEO_PLAY_EN` / `PHOTO_VIEW_EN`（释放约 126KB SRAM 预留） |
| GPU | 硬件初始化保留，libgui 软件层不初始化 |

---

## 五、阶段 2（PSRAM）待办

1. `config.h` 打开：
   ```c
   CHIP_PACKAGE_SUPPORT_PSRAM  1
   NOC_PSRAM_EN                1
   NOC_PSRAM_SIZE              FSIZE_4M
   ```
2. **必须显式关闭**（打开 PSRAM 会被自动连带打开，白占 1.3MB+）：
   ```c
   GUI_USE_SCREENSHOOT  0
   GUI_USE_BLUR         0
   GUI_SPU_PSRAM        0
   AVI_DIALPLATE_EN     0
   ```
3. `lvgl_port_cfg.h`：`LVGL_USE_PSRAM = 1`
   - 自动切换为 2 × 360×360×2B（约 506KB）PSRAM 整屏双缓冲；
   - flush 前 `dcache_writeback_region()`，DMA 用 `|BIT(28)` 别名地址；
4. `lv_conf.h`：`LV_MEM_CUSTOM = 1`，对接 `psram_heap_malloc/free/realloc`。
5. 收益：
   - 局部刷新时 flush 只需推脏行，但数据来自完整 framebuffer（整行完整），可同时解决"局部刷新"和"彩边"问题；
   - 不再整屏重绘，CPU 占用下降。

---

## 六、其它注意事项

1. **所有 `lv_*` 调用只能在 LVGL 任务里执行**，其它线程通过 `os_mq` / `lv_async_call` 投递。
2. `LV_USE_OS = LV_OS_NONE`，用 SDK 的 `os_thread_create` 起 `lvgl_task`。
3. 息屏/唤醒通过 `lvgl_port_suspend/resume` 暂停/恢复，唤醒后强制整屏重绘。
4. 长耗时绘制循环里需要喂狗（`WDT_CLR()`）。
5. `ui.bin` 仍要烧写：GPU 固件从 `UI_BUF_0GPU_GPU_BIN` 加载，原生 GUI 的字库/图片也在这里。
6. 字体/图片资源：LVGL 不能直接使用 SDK 私有格式，需要 `lv_font_conv` 生成；中文按需做子集。
7. 修改 `lv_conf.h` 后 `liblvgl.a` 需要全量重编（110 个文件），预编译脚本会自动处理，首次较慢。

---

## 七、快速回退/开关清单

| 需求 | 操作 |
|---|---|
| 回原生 GUI | `config.h`：`LVGL_EN 0`，然后 Clean + Rebuild |
| 回 LVGL | `config.h`：`LVGL_EN 1`，然后 Clean + Rebuild |
| 选择 QSPI 数据线宽 | `lvgl_port_cfg.h`：`LVGL_QSPI_LANES`（4=`0x32` / 2=`0xA2` / 1=`0x02`） |
| 恢复局部刷新 | `lvgl_port_cfg.h`：`LVGL_FORCE_FULL_WIDTH 0` |
| 恢复视频/相册 | `config.h`：`VIDEO_PLAY_EN 1`、`PHOTO_VIEW_EN 1`（注意 SRAM） |
| 启用 PSRAM | 见"阶段 2 待办" |
