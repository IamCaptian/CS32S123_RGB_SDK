#include "include.h"
#include "hooch_uart1_driver.h"
#include "hooch_uart2_driver.h"

#define UART_HELLO_TASK_STACK       1024
#define UART_HELLO_TASK_PRIORITY    29          //可用范围 15~29, 数值越小优先级越高
#define UART_HELLO_INTERVAL_MS      1000

#define UART_RX_TASK_STACK          1024
#define UART_RX_TASK_PRIORITY       29
#define UART_RX_POLL_MS             5

//用静态线程(栈放在 .bss), 避免 os_thread_create 从 OS 堆分配栈
//OS 堆不够时会打印 "no more space: 400, 0" 并 halt(8102)
static struct os_thread uart_hello_thread;
static u8 uart_hello_stack[UART_HELLO_TASK_STACK] ALIGNED(16);
static struct os_thread uart_rx_thread;
static u8 uart_rx_stack[UART_RX_TASK_STACK] ALIGNED(16);

//每秒在 UART1(TX=PB0) 和 UART2(TX=PB8) 上各发一次 helloworld
static void uart_hello_task(void *param)
{
    unsigned char msg[] = "helloworld\r\n";

    (void)param;

#if TFT_RGB_DOUBLE_BUFFER_TEST
    u32 last_frames = tft_rgb_display_frame_cnt();
    u32 last_tick = tick_get();
#endif

    while (1) {
        user_uart1_transmit(msg, sizeof(msg) - 1);
        user_uart2_transmit(msg, sizeof(msg) - 1);

        //诊断: UART2(PB8/PB9) 每秒打印一次 RX 中断计数和 UART1 寄存器
        //cnt 不再增长时, 看 RXEN(bit7)/RXIE(bit2) 是否还是 1、RXPND(bit9) 是否一直为 1
        printf("[UART2] cnt=%d last_len=%d con=%08x cpnd=%08x\n",
               (int)user_uart2_get_rx_isr_cnt(),
               (int)user_uart2_get_rx_isr_last_len(),
               UART1CON, UART1CPND);

#if TFT_RGB_DOUBLE_BUFFER_TEST
        //后台每秒打印一次实际显示帧数和帧率
        {
            u32 frames = tft_rgb_display_frame_cnt();
            u32 now = tick_get();
            u32 elapsed = now - last_tick;
            u32 delta = frames - last_frames;
            u32 fps = elapsed ? (delta * 1000U / elapsed) : 0U;
            printf("[FPS] frames=%u fps=%u\n", delta, fps);
            last_frames = frames;
            last_tick = now;
        }
#endif

        os_task_sleep(UART_HELLO_INTERVAL_MS);
    }
}

static void uart_hello_task_create(void)
{
    if (os_thread_init(&uart_hello_thread, "uart_hello", uart_hello_task, NULL,
                       uart_hello_stack, sizeof(uart_hello_stack),
                       UART_HELLO_TASK_PRIORITY, 10) != OS_EOK) {
        printf("uart hello task init failed\n");
        return;
    }
    os_thread_startup(&uart_hello_thread);
}

//轮询两路串口收到的数据, 从调试口(PB3)打印出来
static void uart_rx_task(void *param)
{
    unsigned char buf[64];
    int n;
    u32 tick = 0;

    (void)param;

    while (1) {
        n = user_uart1_read(buf, sizeof(buf));
        if (n > 0) {
            //临时诊断: 读完后 FIFO 剩余计数/CON 状态, 确认数据是否真的出队
            printf("[HSUT RX %d] fifo=%d con=%08x ", n, (int)HSUT0FIFOCNT, HSUT0CON);
            print_r(buf, n);
        }

        n = user_uart2_read(buf, sizeof(buf));
        if (n > 0) {
            printf("[UART1 RX %d] ", n);
            print_r(buf, n);
        }

        //临时诊断: 每秒打印一次 HSUT 寄存器, 发送数据时观察哪一位在变
        if (++tick >= (1000 / UART_RX_POLL_MS)) {
            tick = 0;
            printf("[HSUT REG] con=%08x cpnd=%08x baud=%08x rxalv=%d rxadr=%08x fifo=%d\n",
                   HSUT0CON, HSUT0CPND, HSUT0BAUD,
                   (int)HSUT0RXCNT, HSUT0RXADR, (int)HSUT0FIFOCNT);
        }

        os_task_sleep(UART_RX_POLL_MS);
    }
}

static void uart_rx_task_create(void)
{
    if (os_thread_init(&uart_rx_thread, "uart_rx", uart_rx_task, NULL,
                       uart_rx_stack, sizeof(uart_rx_stack),
                       UART_RX_TASK_PRIORITY, 10) != OS_EOK) {
        printf("uart rx task init failed\n");
        return;
    }
    os_thread_startup(&uart_rx_thread);
}

const uint8_t *bt_rf_get_inq_param(void)
{
    return NULL;
}

u8 get_chip_package(void)
{
    return 0;
}

const uint8_t *bt_rf_get_param(void)
{
    //优先使用FT参数，其次自定义参数，最后是库预置参数
    if(xcfg_cb.ft_rf_param_en && bt_get_ft_trim_value(&xcfg_cb.rf_pa_gain)) {
        return (const uint8_t *)&xcfg_cb.rf_pa_gain;
    } else if(xcfg_cb.bt_rf_param_en) {
        return (const uint8_t *)&xcfg_cb.rf_pa_gain;
    }

    return NULL;
}

#if	DONGLE_AUTH_EN
bool check_uid_entryption(void);

const u8 tbl_secret_key[16] = {0xA8, 0xE7, 0xB7, 0x74, 0xD1, 0x04, 0x97, 0x3E, 0x8E, 0xB4, 0x7E, 0x4A, 0x36, 0x99, 0xF2, 0xD7};
const u8* get_alg_tbl(void)
{
    return tbl_secret_key;
}

const u8* get_soft_key(void)
{
    return xcfg_cb.soft_key;
}
#endif

//默认OS_THREAD_MAIN_PRIORITY 30
#if ASR_SELECT
AT(.text.startup.init)
u32 system_get_main_stack_priopity(void)
{
    return 27;
}
#endif

#if	ASR_USBKEY_PSD
// const u8 tbl_secret_key[16] = {0xA8, 0xE7, 0xB7, 0x74, 0xD1, 0x04, 0x97, 0x3E, 0x8E, 0xB4, 0x7E, 0x4A, 0x36, 0x99, 0xF2, 0xD7};
// const u8 tbl_secret_key[16] = {0xF6, 0x7C, 0xB6, 0xBD, 0x50, 0xE8, 0x33, 0xAF, 0x05, 0x15, 0x12, 0x76, 0x18, 0x56, 0x90, 0x99};
// const u8* get_alg_tbl(void)
// {
//     return tbl_secret_key;
// }

WEAK const u8* get_soft_key(void)
{
#if ASR_USBKEY_PSD
    return xcfg_cb.asr_soft_key;
#endif
    return NULL;
}
#endif

//正常启动Main函数
int main(void)
{
    u32 rst_reason, rtccon10;

    //调试: 提前把UART0映射到PB3, 保证bsp_io_init之前的打印也能看到
    uart0_mapping_sel();
    printf("[DBG] main enter\n");

    rst_reason = LVDCON;
    rtccon10 = RTCCON10;
    printf("Hello CS32S123: %08x, CPUID: %d\n", rst_reason, CPUID);
    printf("float print test: %.3f, %f, %f, %f\n", -1.23546f, 1.23546f, -0.0000000000235f, 798956256225.0f);

    if (rst_reason & BIT(24)) {
        bsp_rtc_recode_set(1);
        printf("SW reset\n");
    } else if (rst_reason & BIT(19)) {
        if (rtccon10 & BIT(10)) {
            printf("WKO10S reset\n");
        } else if (rtccon10 & BIT(4)) {
            printf("INBOX reset\n");
        } else if (rtccon10 & BIT(15)) {
            printf("VUSB4S reset\n");
        } else {
            printf("RTC_WDT reset\n");
        }
    } else if (rst_reason & BIT(18)) {
        bsp_rtc_recode_set(1);
        printf("WKUP reset\n");
    } else if (rst_reason & BIT(17) || rtccon10 & BIT(3)) {
        bsp_rtc_recode_set(1);
        printf("VUSB reset\n");
    } else if (rst_reason & BIT(16)) {
        bsp_rtc_recode_set(1);
        printf("WDT reset\n");
    }

#if ASR_SELECT
    thread_asr_create();
#endif //ASR_STACK_EN

    bsp_sys_init();
    user_uart1_init();                          //高速串口 HSUT0: TX=PB1, RX=PB0, 9600
    user_uart2_init(1);                         //UART1外设: TX=PB8, RX=PB9, 9600
                                                //mode 必须为 1: 这版 SDK 的 uart_init 要求 rx_isr 非空
    uart_hello_task_create();
    uart_rx_task_create();
#if (GUI_SELECT == GUI_LCD_480_ST7701S) || (GUI_SELECT == GUI_LCD_1024_600_OTP) || (GUI_SELECT == GUI_LCD_800_480_OTP)
#if BUCK_MODE_EN && XCFG_BUCK_MODE_EN
    // Allow RGB to stabilize before enabling BUCK.
    WDT_CLR();
    delay_ms(800);
    set_buck_mode(1);
#endif
#endif
#if (GUI_SELECT == GUI_LCD_1024_600_OTP) || (GUI_SELECT == GUI_LCD_800_480_OTP)
    // 参考厂家1024x600测试代码: 系统初始化完成后再启动LCD扫描, 避免面板复位未完成就送帧
    printf("[RGB-LATE-BOOT] CON=%08x PEND=%08x ADR=%08x\n", LCDCON, LCDPEND, LCDADR);
    LCDCON |= BIT(1);
#endif
#if	DONGLE_AUTH_EN
    if (check_uid_entryption() == false) {
        printf("Dongle authorization verification failed!\n");
    } else {
        printf("Dongle authorization verification successful!\n");
    }
#endif
    func_run();
    return 0;
}

//升级完成
void update_complete(int mode)
{
    printf("update_complete: %d\n", mode);
    bsp_update_init();
    if (mode == 0) {
        WDT_DIS();
        while (1);
    }
    WDT_RST();
}
