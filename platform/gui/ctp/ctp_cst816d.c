#include "include.h"

#if (CTP_SELECT == CTP_CST816D)

// CST816D 触控芯片驱动 (移植自 BK7258 tp_cst816d.c)
// I2C地址: 0x15 (7bit), 写0x2A / 读0x2B, 单字节寄存器地址
// 芯片ID: 寄存器 0xA7 = 0xB6
// 读报点: 从寄存器 0x00 连续读 7 字节
//   [0]=状态  [1]=手势  [2]=手指数  [3]=XPOSH  [4]=XPOSL  [5]=YPOSH  [6]=YPOSL
//   XPOSH: bit[7:6]=事件(0=按下, 1=抬起, 2=持续/移动), bit[3:0]=X 高4bit
//   YPOSH: bit[3:0]=Y 高4bit
// 初始化: 报点率 0xEE=0x02(20ms), 中断控制 0xFA=0x60, 关闭自动休眠 0xFE=0x01

#define TRACE_EN                1

#if TRACE_EN
#define TRACE(...)              printf(__VA_ARGS__)
#else
#define TRACE(...)
#endif

#define CST816D_CHIP_ID_REG     0xA7
#define CST816D_PRODUCT_ID      0xB6
#define CST816D_REG_POINT       0x00
#define CST816D_POINT_LEN       7                   //状态/手势/手指数/XY(4) = 7字节

#define CST816D_REG_PUSHTIMER   0xEE                //报点周期
#define CST816D_REG_IRQCRTL     0xFA                //中断控制
#define CST816D_REG_DISAUTOSLEEP 0xFE               //禁止自动休眠
#define CST816D_PUSHTIMER_VAL   0x02                //报点率 2*10ms = 20ms
#define CST816D_IRQCRTL_VAL     0x60
#define CST816D_DISAUTOSLEEP_VAL 0x01

#define CST816D_EVENT_DOWN      0
#define CST816D_EVENT_UP        1
#define CST816D_EVENT_MOVE      2

#define CST816D_ID_RETRY_CNT    10                  //复位后读ID重试次数
#define CST816D_ID_RETRY_MS     20                  //读ID重试间隔(ms)

// 坐标方向调整(按实际触屏与屏幕安装方向修改, 可在 project config.h 覆盖)
#ifndef CST816D_XY_SWAP
#define CST816D_XY_SWAP         0
#endif
#ifndef CST816D_X_REVERSE
#define CST816D_X_REVERSE       0
#endif
#ifndef CST816D_Y_REVERSE
#define CST816D_Y_REVERSE       0
#endif
// 芯片原始坐标量程(用于缩放到屏幕分辨率, 可在 project config.h 覆盖)
#ifndef CST816D_RAW_X_MAX
#define CST816D_RAW_X_MAX       (GUI_SCREEN_WIDTH)
#endif
#ifndef CST816D_RAW_Y_MAX
#define CST816D_RAW_Y_MAX       (GUI_SCREEN_HEIGHT)
#endif

#define CST816D_I2C_WADDR       ((u8)((TP_IIC_ADDR) << 1))
#define CST816D_I2C_RADDR       ((u8)(((TP_IIC_ADDR) << 1) | 1))

static u8 ctp_cst816d_buf[CST816D_POINT_LEN];
static u8 ctp_cst816d_val;
static s32 ctp_cst816d_last_x;
static s32 ctp_cst816d_last_y;

extern i2c_t *CTP_IIC;

// 等待本次IIC传输完成并清中断标志
static bool ctp_cst816d_i2c_wait_done(void)
{
    u32 ticks = tick_get();

    while (!(CTP_IIC->sfr->IICxCON0 & BIT(31))) {
        if (tick_check_expire(ticks, 20)) {
            return false;
        }
    }
    CTP_IIC->sfr->IICxCON0 |= BIT(29);                //Clear Pending

    return true;
}

// 单字节寄存器读(阻塞, 初始化用)
static bool ctp_cst816d_reg_read(u8 reg, u8 *data, u16 len)
{
    CTP_IIC->sfr->IICxCMDA = ((u32)reg << 8) | CST816D_I2C_WADDR;
    CTP_IIC->sfr->IICxCON1 = BIT(10) | BIT(5) | BIT(4) | BIT(3); //WDATA|REG_ADDR_0|DEV_ADDR0|START(无STOP)
    CTP_IIC->sfr->IICxDMACNT = 0;
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK
    if (!ctp_cst816d_i2c_wait_done()) {
        return false;
    }

    CTP_IIC->sfr->IICxCON1 = BIT(12) | BIT(11) | BIT(9) | BIT(8) | BIT(7); //NACK|STOP|RDATA|DEV_ADDR1|START
    CTP_IIC->sfr->IICxCMDA = (u32)CST816D_I2C_RADDR << 24;
    CTP_IIC->sfr->IICxDMAADR = DMA_ADR(data);
    CTP_IIC->sfr->IICxDMACNT = ((len - 1) << 16) | BIT(0);
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK
    return ctp_cst816d_i2c_wait_done();
}

// 单字节寄存器写1字节(阻塞, 初始化用), 对应原生驱动的 SENSOR_I2C_WRITE
static bool ctp_cst816d_reg_write(u8 reg, u8 val)
{
    ctp_cst816d_val = val;
    CTP_IIC->sfr->IICxCMDA = ((u32)reg << 8) | CST816D_I2C_WADDR;
    CTP_IIC->sfr->IICxCON1 = BIT(11) | BIT(10) | BIT(5) | BIT(4) | BIT(3); //STOP|WDATA|REG_ADDR_0|DEV_ADDR0|START
    CTP_IIC->sfr->IICxDMAADR = DMA_ADR(&ctp_cst816d_val);
    CTP_IIC->sfr->IICxDMACNT = BIT(1) | BIT(0);        //写1字节
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK

    return ctp_cst816d_i2c_wait_done();
}

bool ctp_cst816d_init(void)
{
    u8 id = 0;
    bool found = false;
    int i;

    ctp_cst816d_last_x = 0;
    ctp_cst816d_last_y = 0;

    //复位后芯片需要稳定时间, 读ID重试
    for (i = 0; i < CST816D_ID_RETRY_CNT; i++) {
        id = 0;
        if (ctp_cst816d_reg_read(CST816D_CHIP_ID_REG, &id, 1) && (id == CST816D_PRODUCT_ID)) {
            found = true;
            break;
        }
        if (i < (CST816D_ID_RETRY_CNT - 1)) {
            delay_ms(CST816D_ID_RETRY_MS);
        }
    }
    TRACE("CTP CST816D id: 0x%02X%s\n", id, found ? "" : " (mismatch)");
    if (!found) {
        return false;
    }

    //按原生驱动 cst816d_init 配置: 报点周期 / 中断控制 / 关闭自动休眠
    bool cfg_ok;
    cfg_ok  = ctp_cst816d_reg_write(CST816D_REG_PUSHTIMER, CST816D_PUSHTIMER_VAL);
    cfg_ok &= ctp_cst816d_reg_write(CST816D_REG_IRQCRTL, CST816D_IRQCRTL_VAL);
    cfg_ok &= ctp_cst816d_reg_write(CST816D_REG_DISAUTOSLEEP, CST816D_DISAUTOSLEEP_VAL);
    TRACE("CTP CST816D cfg: push=%d irq=0x%02X nosleep=1 %s\n",
          CST816D_PUSHTIMER_VAL, CST816D_IRQCRTL_VAL, cfg_ok ? "" : "(write fail)");

    TRACE("CTP CST816D init ok\n");
    return true;
}

// 中断里KICK读报点(从寄存器0x00连读7字节)
AT(.com_text.ctp)
void ctp_cst816d_readkick(void)
{
    ctp_iic_readkick(ctp_cst816d_buf, CST816D_REG_POINT, CST816D_POINT_LEN);
}

AT(.com_text.ctp)
bool ctp_cst816d_get_point(s32 *x, s32 *y)
{
    u8 finger_num = ctp_cst816d_buf[2];
    u8 event = ctp_cst816d_buf[3] >> 6;
    s32 px = ((s32)(ctp_cst816d_buf[3] & 0x0F) << 8) | ctp_cst816d_buf[4];
    s32 py = ((s32)(ctp_cst816d_buf[5] & 0x0F) << 8) | ctp_cst816d_buf[6];

    //无手指或抬起事件: 上报抬起, 坐标保留上次值
    if ((finger_num == 0) || (event == CST816D_EVENT_UP)) {
        *x = ctp_cst816d_last_x;
        *y = ctp_cst816d_last_y;
        return false;
    }

#if CST816D_XY_SWAP
    {
        s32 tmp = px;
        px = py;
        py = tmp;
    }
    //交换后 px 来自原始Y, py 来自原始X, 按各自原始量程缩放到屏幕分辨率
    px = (px * (GUI_SCREEN_WIDTH - 1)) / CST816D_RAW_Y_MAX;
    py = (py * (GUI_SCREEN_HEIGHT - 1)) / CST816D_RAW_X_MAX;
#else
    px = (px * (GUI_SCREEN_WIDTH - 1)) / CST816D_RAW_X_MAX;
    py = (py * (GUI_SCREEN_HEIGHT - 1)) / CST816D_RAW_Y_MAX;
#endif
#if CST816D_X_REVERSE
    px = (GUI_SCREEN_WIDTH - 1) - px;
#endif
#if CST816D_Y_REVERSE
    py = (GUI_SCREEN_HEIGHT - 1) - py;
#endif
    if (px < 0) {
        px = 0;
    } else if (px >= GUI_SCREEN_WIDTH) {
        px = GUI_SCREEN_WIDTH - 1;
    }
    if (py < 0) {
        py = 0;
    } else if (py >= GUI_SCREEN_HEIGHT) {
        py = GUI_SCREEN_HEIGHT - 1;
    }

    ctp_cst816d_last_x = px;
    ctp_cst816d_last_y = py;

    *x = px;
    *y = py;

    return true;
}

#endif //CTP_CST816D
