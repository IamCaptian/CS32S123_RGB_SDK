#include "include.h"
#include "hooch_ir_tx_driver.h"

/*
 * 红外发射驱动（硬件 IRTX），每次发送指定个数的 38kHz 载波周期
 * 引脚: PB11 (复用功能 IRTX-G4，此脚未接 32.768kHz 晶振)
 *
 * 原理:
 *   IRTX 由“38kHz 载波发生器 + 电平时长引擎”组成：
 *     电平条目 bit15 = 1 -> 该时长内输出 38kHz 载波(mark)
 *     电平条目 bit14:0    -> 持续 tick 数
 *   送一条“mark + N tick”的条目，硬件就输出 N tick 的载波。
 *   实测时长计数时钟为 500kHz(1 tick = 2us)，4MHz 载波分频 105 -> 38.095kHz，
 *   所以 16 个周期 = 16 * 105 * 500k / 4M = 210 tick = 420us。
 *
 * 说明:
 *   寄存器位定义取自厂家 CS32S123_ir 代码 (bsp/irtx.c 新版寄存器)。
 */

/* IRTXCON 位定义 */
#define IRTX_BIT_EN         BIT(0)      /* 模块使能 */
#define IRTX_BIT_KST        BIT(1)      /* 启动一次发送 */
#define IRTX_BIT_INV        BIT(2)      /* 输出反相 */
#define IRTX_BIT_CWEN       BIT(4)      /* 载波使能 */
#define IRTX_CWLEN_SHF      8           /* 载波分频长度 */
#define IRTX_CWDUTY_SHF     16          /* 载波占空比 */

/* IRDMACON 位定义 */
#define IRTX_BIT_RDMAEN     BIT(0)      /* DMA 读使能 */

/* 电平条目 bit15 = 1: 该时长内发载波 */
#define IRTX_LVL_MARK       BIT(15)

/* 载波源: 0 = x24m_div12(2MHz), 1 = x24m_div6(4MHz) */
#define IR_TX_MODCLK_SEL    1
#define IR_TX_MODCLK_FREQ   4000000u

#define IR_TX_CARRIER_FREQ  38000u      /* 38kHz */
#define IR_TX_DUTY_PCT      50u         /* 占空比 50% */

/* 电平条目时长计数时钟: 实测 CLKCON1[31:30]=1 时为 500kHz(1 tick = 2us) */
#define IR_TX_TIMEBASE_HZ   500000u

/* 输出极性: 0 = 空闲低电平(载波时高)，1 = 反相(空闲高电平) */
#define IR_TX_OUTPUT_INVERT 0

/* 电平表必须放 SRAM，且 4 字节对齐 */
static uint16_t s_ir_tx_tbl[1] __attribute__((aligned(4)));
static u32 s_ir_tx_cw_div;              /* 载波分频值 */
static u32 s_ir_tx_con;                 /* IRTXCON 配置 */
static bool s_ir_tx_inited;

void user_ir_tx_init(void)
{
    /* 1. 模块时钟 + 时钟源 */
    CLKGAT0 |= BIT(20);                                     /* IRTX 模块时钟 */
    /* 时长时基: x24m_div24 = 1MHz (CLKCON1[31:30] = 1) */
    CLKCON1 = (CLKCON1 & ~(3u << 30)) | (1u << 30);
    /* 载波源: CLKCON1[27] */
    CLKCON1 = (CLKCON1 & ~BIT(27)) | ((u32)IR_TX_MODCLK_SEL << 27);

    /* 2. PB11 -> IRTX-G4 */
    FUNCMCON3 = (FUNCMCON3 & ~(0xFu << 12)) | (4u << 12);

    gpio_t gpio;
    gpio_cfg_init(&gpio, IO_PB11);
    if (gpio.sfr) {
        gpio.sfr[GPIOxDE]  |= BIT(gpio.num);        /* 数字使能 */
        gpio.sfr[GPIOxDIR] &= ~BIT(gpio.num);       /* 输出方向 */
        gpio.sfr[GPIOxFEN] |= BIT(gpio.num);        /* 复用功能 */
        gpio.sfr[GPIOxPU]  &= ~BIT(gpio.num);       /* 关闭上拉 */
        gpio.sfr[GPIOxPD]  &= ~BIT(gpio.num);       /* 关闭下拉 */
    }

    /* 3. 38kHz 载波配置 */
    u32 div  = (IR_TX_MODCLK_FREQ + IR_TX_CARRIER_FREQ / 2) / IR_TX_CARRIER_FREQ;
    u32 duty = (div * IR_TX_DUTY_PCT + 50) / 100;
    if (duty == 0) {
        duty = 1;
    }
    if (duty > div) {
        duty = div;
    }
    s_ir_tx_cw_div = div;

    s_ir_tx_con = IRTX_BIT_EN
                | IRTX_BIT_CWEN
                | ((div - 1) << IRTX_CWLEN_SHF)
                | ((duty - 1) << IRTX_CWDUTY_SHF);
#if IR_TX_OUTPUT_INVERT
    s_ir_tx_con |= IRTX_BIT_INV;
#endif

    IRTXCON   = s_ir_tx_con;
    IRDMACON  = 0;
    IRTXPEND  = BIT(0);
    IRDMAPEND = BIT(0) | BIT(1);

    s_ir_tx_inited = true;
}

void user_ir_tx_send_pulses(unsigned int pulses)
{
    if (!s_ir_tx_inited) {
        user_ir_tx_init();
    }
    if (pulses == 0) {
        return;
    }

    /* 时长 tick = pulses * 载波周期(us) * 计数时钟(Hz) / 1e6
     *           = pulses * div * IR_TX_TIMEBASE_HZ / mod_freq */
    u64 ticks = ((u64)pulses * s_ir_tx_cw_div * IR_TX_TIMEBASE_HZ + IR_TX_MODCLK_FREQ / 2)
                / IR_TX_MODCLK_FREQ;
    if (ticks == 0) {
        ticks = 1;
    }
    if (ticks > 0x7FFF) {
        ticks = 0x7FFF;
    }

    /* 清上一帧状态 */
    IRDMACON  = 0;
    IRTXPEND  = BIT(0);
    IRDMAPEND = BIT(0) | BIT(1);

    s_ir_tx_tbl[0] = IRTX_LVL_MARK | (u32)ticks;
    dcache_writeback_region(s_ir_tx_tbl, sizeof(s_ir_tx_tbl));

    /* 先使能模块，再单独写 KST，避免 EN 和 KST 同时 0->1 丢失启动边沿 */
    IRTXCON = s_ir_tx_con;
    delay_us(1);

    IRDMAIADR  = (u32)s_ir_tx_tbl;
    IRDMAISIZE = 0;                             /* 1 个电平条目 */
    IRDMACON   = IRTX_BIT_RDMAEN;
    IRTXCON    = s_ir_tx_con | IRTX_BIT_KST;    /* 启动发送 */

    /* 等这一帧发完(带超时，防止异常卡死) */
    u32 timeout = 2000000u;
    while (!(IRTXPEND & BIT(0)) && timeout) {
        timeout--;
    }
    IRTXPEND  = BIT(0);
    IRDMAPEND = BIT(0) | BIT(1);
}

void user_ir_tx_send_once(void)
{
    user_ir_tx_send_pulses(16);
}
