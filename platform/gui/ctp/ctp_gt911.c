#include "include.h"

#if (CTP_SELECT == CTP_GT911)

// GT911 触控芯片驱动 (GT911/GT9147 寄存器兼容)
// 读报点: 先读 0x814E 状态(bit7=就绪, bit3:0=点数), 就绪后读 0x814F 起第一个点:
//   点[0]=track id, 点[1..2]=X(低,高), 点[3..4]=Y(低,高), 点[5..7]=大小/保留
// 读完有效报文后必须向 0x814E 写 0 清标志, 否则不会产生下一次中断
// 参考 BK7258 tp_gt911.c: 先读状态字节, 就绪时再读点数据(0x814F开始), 最后无论
// 成功与否都写0清状态; 这里改为主循环阻塞轮询读取, 不再依赖IIC中断多步状态机
// 注意: 不写入厂家例程里的 186 字节配置表(该表是 480x800 的),
//       直接使用芯片内部已有配置, 避免改坏当前屏的分辨率/参数
//
// I2C 说明:
//   GT911 是 16bit 寄存器地址(高字节先发), 兼容的 7bit 地址由复位时 INT 电平决定:
//     INT 拉低 -> 0x5D (8bit 0xBA/0xBB)
//     INT 拉高 -> 0x14 (8bit 0x28/0x29)
//   这里按 TP_IIC_ADDR 先试, 再自动尝试另一个地址
//   读写时序参照 SDK 的 bsp_i2c.c: 先写寄存器地址(不产生STOP), 再用 START_FLAG1 读数据,
//   避免 2 字节寄存器地址单次 KICK 组合时序读回全 0xFF

#define GT911_TRACE_EN          1

#if GT911_TRACE_EN
#define GT911_TRACE(...)        printf(__VA_ARGS__)
#else
#define GT911_TRACE(...)
#endif

#define GT911_REG_CONFIG_VERSION 0x8047
#define GT911_REG_PRODUCT_ID     0x8140
#define GT911_REG_STATUS         0x814E
#define GT911_REG_POINT1         0x814F

#define GT911_STATUS_READY       0x80
#define GT911_POINT_SIZE         8

#define GT911_ID_RETRY_CNT       10
#define GT911_ID_RETRY_MS        20
#define GT911_WAIT_TIMEOUT_MS    20                 //初始化/清状态超时(ms)
#define GT911_POLL_TIMEOUT_MS    3                  //轮询读取超时(ms), 避免卡住主循环

// 坐标方向调整(按实际触屏与屏幕安装方向修改, 可在 project config.h 覆盖)
// 默认与厂家横屏用法一致: x = 宽 - 原始Y, y = 原始X
#ifndef GT911_XY_SWAP
#define GT911_XY_SWAP            1
#endif
#ifndef GT911_X_REVERSE
#define GT911_X_REVERSE          1
#endif
#ifndef GT911_Y_REVERSE
#define GT911_Y_REVERSE          0
#endif

#define GT911_I2C_WADDR(addr)    ((u8)((addr) << 1))
#define GT911_I2C_RADDR(addr)    ((u8)(((addr) << 1) | 1))

static u8 ctp_gt911_buf[GT911_POINT_SIZE];
static u8 ctp_gt911_tx[2];
static u8 ctp_gt911_addr = TP_IIC_ADDR;             //当前使用的7bit地址
static s32 ctp_gt911_x;                             //最后一次有效坐标
static s32 ctp_gt911_y;
static u16 ctp_gt911_raw_x_max = 1024;              //芯片配置的原始X最大坐标
static u16 ctp_gt911_raw_y_max = 600;               //芯片配置的原始Y最大坐标

extern i2c_t *CTP_IIC;
extern bool ctp_kick_status;

// 等待本次IIC传输完成并清Pending
static bool ctp_gt911_wait_done(u32 timeout_ms)
{
    u32 ticks = tick_get();

    while (!(CTP_IIC->sfr->IICxCON0 & BIT(31))) {
        if (tick_check_expire(ticks, timeout_ms)) {
            return false;
        }
    }
    CTP_IIC->sfr->IICxCON0 |= BIT(29);                //Clear Pending

    return true;
}

// 只KICK写16bit寄存器(不等待), 用于中断里清0x814E状态
// 时序: CMDA放寄存器高字节, DMA发 [寄存器低字节, 数据...]
AT(.com_text.ctp)
static void ctp_gt911_write_reg1_kick(u16 reg, u8 val)
{
    ctp_gt911_tx[0] = (u8)(reg & 0xFF);
    ctp_gt911_tx[1] = val;

    CTP_IIC->sfr->IICxCMDA = ((u32)(reg >> 8) << 8) | GT911_I2C_WADDR(ctp_gt911_addr);
    CTP_IIC->sfr->IICxCON1 = BIT(11) | BIT(10) | BIT(5) | BIT(4) | BIT(3); //STOP|WDATA|REG_ADDR_0|DEV_ADDR0|START
    CTP_IIC->sfr->IICxDMAADR = DMA_ADR(ctp_gt911_tx);
    CTP_IIC->sfr->IICxDMACNT = ((u32)(sizeof(ctp_gt911_tx) - 1) << 16) | BIT(1) | BIT(0);
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK
}

// 写16bit寄存器(阻塞, 线程上下文调用)
static bool ctp_gt911_write_reg1(u16 reg, u8 val, u32 timeout_ms)
{
    ctp_gt911_write_reg1_kick(reg, val);
    return ctp_gt911_wait_done(timeout_ms);
}

// 第一阶段: 写16bit寄存器地址, 不产生STOP, 等待后面读数据时发重复START
// 时序: CMDA放寄存器高字节, DMA发寄存器低字节
AT(.com_text.ctp)
static void ctp_gt911_reg_addr_kick(u16 reg)
{
    ctp_gt911_tx[0] = (u8)(reg & 0xFF);

    CTP_IIC->sfr->IICxDMACNT = 0;
    CTP_IIC->sfr->IICxCMDA = ((u32)(reg >> 8) << 8) | GT911_I2C_WADDR(ctp_gt911_addr);
    CTP_IIC->sfr->IICxCON1 = BIT(10) | BIT(5) | BIT(4) | BIT(3); //WDATA|REG_ADDR_0|DEV_ADDR0|START(无STOP)
    CTP_IIC->sfr->IICxDMAADR = DMA_ADR(ctp_gt911_tx);
    CTP_IIC->sfr->IICxDMACNT = BIT(1) | BIT(0);        //DMA写1字节
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK
}

// 第二阶段: 重复START后连续读 len 字节
AT(.com_text.ctp)
static void ctp_gt911_data_read_kick(u8 *buf, u16 len)
{
    CTP_IIC->sfr->IICxCON1 = BIT(12) | BIT(11) | BIT(9) | BIT(8) | BIT(7); //NACK|STOP|RDATA|DEV_ADDR1|START
    CTP_IIC->sfr->IICxCMDA = (u32)GT911_I2C_RADDR(ctp_gt911_addr) << 24;
    CTP_IIC->sfr->IICxDMAADR = DMA_ADR(buf);
    CTP_IIC->sfr->IICxDMACNT = ((u32)(len - 1) << 16) | BIT(0);
    CTP_IIC->sfr->IICxCON0 |= BIT(28);                //KICK
}

// 读16bit寄存器(阻塞, 线程上下文调用)
static bool ctp_gt911_read_regs(u16 reg, u8 *buf, u16 len, u32 timeout_ms)
{
    if (len == 0) {
        return false;
    }

    ctp_gt911_reg_addr_kick(reg);
    if (!ctp_gt911_wait_done(timeout_ms)) {
        return false;
    }
    ctp_gt911_data_read_kick(buf, len);
    return ctp_gt911_wait_done(timeout_ms);
}

// 复位时序同时确定I2C地址: 复位释放时 INT 低选0x5D, INT高选0x14
static void ctp_gt911_reset(u8 addr)
{
    if (addr == 0x14) {
        port_gpio_set_in(PORT_CTP_INT, GPIOxPU);      //INT 拉高 -> 地址 0x14
    } else {
        port_gpio_set_out(PORT_CTP_INT, 0);           //INT 拉低 -> 地址 0x5D
    }
    PORT_CTP_RST_L();
    delay_5ms(1);                                     //5ms
    PORT_CTP_RST_H();
    delay_5ms(2);                                     //10ms
    port_gpio_set_in(PORT_CTP_INT, 0);                //释放INT为浮空输入
    delay_5ms(16);                                    //80ms, 等待芯片启动
}

static bool ctp_gt911_probe(u8 addr)
{
    u8 id[4];
    u8 cfg_ver = 0;
    int i;

    ctp_gt911_addr = addr;
    ctp_gt911_reset(addr);

    for (i = 0; i < GT911_ID_RETRY_CNT; i++) {
        memset(id, 0, sizeof(id));
        ctp_gt911_read_regs(GT911_REG_PRODUCT_ID, id, sizeof(id), GT911_WAIT_TIMEOUT_MS);
        if ((id[0] == '9') && (id[1] == '1') && ((id[2] == '1') || (id[2] == '4'))) {
            memset(&cfg_ver, 0, sizeof(cfg_ver));
            ctp_gt911_read_regs(GT911_REG_CONFIG_VERSION, &cfg_ver, 1, GT911_WAIT_TIMEOUT_MS);
            GT911_TRACE("CTP GT911 addr 0x%02X id: %c%c%c%c cfg:0x%02X\n",
                        addr, id[0], id[1], id[2], id[3], cfg_ver);
            return true;
        }
        if (i == (GT911_ID_RETRY_CNT - 1)) {
            GT911_TRACE("CTP GT911 addr 0x%02X id: %02X %02X %02X %02X cfg:0x%02X\n",
                        addr, id[0], id[1], id[2], id[3], cfg_ver);
        }
        delay_ms(GT911_ID_RETRY_MS);
    }

    return false;
}

bool ctp_gt911_init(void)
{
    bool found = false;

    ctp_kick_status = false;

    if (ctp_gt911_probe(TP_IIC_ADDR)) {
        found = true;
    } else {
        u8 other = (TP_IIC_ADDR == 0x14) ? 0x5D : 0x14;
        found = ctp_gt911_probe(other);
        if (!found) {
            ctp_gt911_addr = TP_IIC_ADDR;
            GT911_TRACE("CTP GT911 init fail, no device at 0x%02X/0x%02X\n", TP_IIC_ADDR, other);
            return false;
        }
    }

    //读取芯片配置里的原始最大坐标(0x8048/0x8049=X, 0x804A/0x804B=Y), 用于坐标缩放
    {
        u8 cfg[5];

        if (ctp_gt911_read_regs(GT911_REG_CONFIG_VERSION, cfg, sizeof(cfg), GT911_WAIT_TIMEOUT_MS)) {
            u16 xmax = (u16)cfg[1] | ((u16)cfg[2] << 8);
            u16 ymax = (u16)cfg[3] | ((u16)cfg[4] << 8);
            if ((xmax >= 64) && (xmax <= 4096)) {
                ctp_gt911_raw_x_max = xmax;
            }
            if ((ymax >= 64) && (ymax <= 4096)) {
                ctp_gt911_raw_y_max = ymax;
            }
            GT911_TRACE("CTP GT911 cfg ver:0x%02X rawXmax:%u rawYmax:%u\n",
                        cfg[0], ctp_gt911_raw_x_max, ctp_gt911_raw_y_max);
        }
    }

    //清一次状态寄存器, 防止上电残留数据触发误报点
    ctp_gt911_write_reg1(GT911_REG_STATUS, 0, GT911_WAIT_TIMEOUT_MS);

    GT911_TRACE("CTP GT911 init ok, addr 0x%02X\n", ctp_gt911_addr);
    return true;
}

// IIC1总线恢复: 复位控制器并用GPIO发9个SCL时钟释放可能被从机拉低的SDA
// (线程上下文调用)
static void ctp_gt911_i2c_recover(void)
{
    gpio_t scl, sda;
    int i;

    GT911_TRACE("CTP GT911 i2c recover\n");

    CTP_IIC->sfr->IICxDMACNT = 0;
    CTP_IIC->sfr->IICxCON0 = 0;
    RSTCON0 &= ~BIT(7);                               //复位IIC1
    delay_us(10);

    bsp_gpio_cfg_init(&scl, PORT_CTP_SCL);
    bsp_gpio_cfg_init(&sda, PORT_CTP_SDA);

    //先把SCL/SDA都释放为高(开漏方式: 输出低用out0, 释放高用输入+上拉)
    port_gpio_set_in(PORT_CTP_SDA, GPIOxPU);
    port_gpio_set_in(PORT_CTP_SCL, GPIOxPU);
    delay_us(10);

    for (i = 0; i < 9; i++) {
        port_gpio_set_out(PORT_CTP_SCL, 0);
        delay_us(10);
        port_gpio_set_in(PORT_CTP_SCL, GPIOxPU);
        delay_us(10);
    }
    //补一个STOP: SCL高时SDA由低到高
    port_gpio_set_out(PORT_CTP_SDA, 0);
    delay_us(10);
    port_gpio_set_in(PORT_CTP_SCL, GPIOxPU);
    delay_us(10);
    port_gpio_set_in(PORT_CTP_SDA, GPIOxPU);
    delay_us(10);

    //恢复IIC1引脚功能(与bsp_i2c_init一致)
    scl.sfr[GPIOxDIR] |= BIT(scl.num);
    sda.sfr[GPIOxDIR] |= BIT(sda.num);
    scl.sfr[GPIOxPU] |= BIT(scl.num);
    sda.sfr[GPIOxPU] |= BIT(sda.num);
    scl.sfr[GPIOxDE] |= BIT(scl.num);
    sda.sfr[GPIOxDE] |= BIT(sda.num);
    scl.sfr[GPIOxFEN] |= BIT(scl.num);
    sda.sfr[GPIOxFEN] |= BIT(sda.num);

    RSTCON0 |= BIT(7);                                //释放IIC1复位
    delay_us(10);
    CTP_IIC->sfr->IICxCON0 = BIT(0) | (15U << 4) | BIT(10);  //EN + 分频 + WSCL_OPT(不开IIC中断)
    delay_us(10);
}

// 主循环轮询读取一次GT911状态(参考BK7258 tp_gt911.c的流程)
// 返回1: 读到一帧新报文(含抬起), press/x/y有效; 返回0: 无新数据或读取失败
u8 ctp_gt911_poll_read(u8 *press, s32 *x, s32 *y)
{
    u8 status = 0;

    if (!ctp_gt911_read_regs(GT911_REG_STATUS, &status, 1, GT911_POLL_TIMEOUT_MS)) {
        ctp_gt911_i2c_recover();
        return 0;
    }

    //状态bit7=0表示还没有新数据, 不清状态、不上报(避免提前发出抬起)
    if (!(status & GT911_STATUS_READY)) {
        return 0;
    }

    if (status & 0x0F) {
        memset(ctp_gt911_buf, 0, sizeof(ctp_gt911_buf));
        if (!ctp_gt911_read_regs(GT911_REG_POINT1, ctp_gt911_buf, sizeof(ctp_gt911_buf), GT911_POLL_TIMEOUT_MS)) {
            ctp_gt911_i2c_recover();
            return 0;
        }

        s32 px = (s32)ctp_gt911_buf[1] | ((s32)ctp_gt911_buf[2] << 8);
        s32 py = (s32)ctp_gt911_buf[3] | ((s32)ctp_gt911_buf[4] << 8);

#if GT911_XY_SWAP
        {
            s32 tmp = px;
            px = py;
            py = tmp;
            //交换后 px 来自原始Y, py 来自原始X, 按各自原始量程缩放到屏幕分辨率
            px = (px * (GUI_SCREEN_WIDTH - 1)) / ctp_gt911_raw_y_max;
            py = (py * (GUI_SCREEN_HEIGHT - 1)) / ctp_gt911_raw_x_max;
        }
#else
        px = (px * (GUI_SCREEN_WIDTH - 1)) / ctp_gt911_raw_x_max;
        py = (py * (GUI_SCREEN_HEIGHT - 1)) / ctp_gt911_raw_y_max;
#endif
#if GT911_X_REVERSE
        px = (GUI_SCREEN_WIDTH - 1) - px;
#endif
#if GT911_Y_REVERSE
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

        ctp_gt911_x = px;
        ctp_gt911_y = py;
        *press = 1;
    } else {
        //触摸点数为0: 抬起, 坐标保留上次值
        *press = 0;
    }

    *x = ctp_gt911_x;
    *y = ctp_gt911_y;

    //无论成功与否都向0x814E写0清状态(与BK驱动一致), 否则不会产生下一次中断
    if (!ctp_gt911_write_reg1(GT911_REG_STATUS, 0, GT911_POLL_TIMEOUT_MS)) {
        ctp_gt911_i2c_recover();
    }

    return 1;
}

#endif //CTP_GT911
