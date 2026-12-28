#include "include.h"
#include "hooch_uart0_cli.h"
#if TUYA_HOME_LAYOUT_EN
#include "tuya_home_layout.h"
#include "tuya_device_layout.h"
#endif
#include <string.h>

/*
 * 日志口 UART0 双线模式:
 *   TX = PB3 (与 printf 日志共用)
 *   RX = PB4
 * 接收: rx_isr 中断回调 + 环形缓冲, CLI 任务轮询解析命令
 */
#define UART0_CLI_BAUD          1500000
#define UART0_CLI_RING_SIZE     128
#define UART0_CLI_LINE_MAX      64
#define UART0_CLI_ARG_MAX       8
#define UART0_CLI_TASK_STACK    1024
#define UART0_CLI_TASK_PRIORITY 29
#define UART0_CLI_POLL_MS       10

typedef void (*uart0_cli_cmd_fn_t)(int argc, char **argv);

typedef struct {
    const char *name;
    const char *help;
    uart0_cli_cmd_fn_t handler;
} uart0_cli_cmd_t;

static u8 s_rx_ring[UART0_CLI_RING_SIZE];
static volatile u16 s_rx_head;
static volatile u16 s_rx_tail;
static volatile bool s_log_enabled = true;

static char s_line[UART0_CLI_LINE_MAX];
static u16 s_line_len;

static struct os_thread s_cli_thread;
static u8 s_cli_stack[UART0_CLI_TASK_STACK] ALIGNED(16);

/* 原始输出, 不受 log on/off 影响 */
static void cli_write(const char *str)
{
    if (str == NULL) {
        return;
    }
    while (*str != '\0') {
        uart_putchar(*str++);
    }
}

static void cli_writeln(const char *str)
{
    cli_write(str);
    cli_write("\r\n");
}

static void cli_cmd_help(int argc, char **argv);
static void cli_cmd_log(int argc, char **argv);
#if TUYA_HOME_LAYOUT_EN
static void cli_cmd_layout(int argc, char **argv);
static void cli_cmd_devlayout(int argc, char **argv);
#endif

static const uart0_cli_cmd_t s_cli_cmds[] = {
    {"help", "show command list", cli_cmd_help},
    {"log",  "log {on|off|status}", cli_cmd_log},
#if TUYA_HOME_LAYOUT_EN
    {"layout", "switch home layout: layout {0..7|name}", cli_cmd_layout},
    {"devlayout", "switch device layout: devlayout {0..7|name}", cli_cmd_devlayout},
#endif
};

/* 日志输出开关: 通过 my_printf_init 接管后, 所有 printf 都会走这里 */
AT(.com_text.hooch_uart0_cli)
static void cli_log_putchar(char ch)
{
    if (s_log_enabled) {
        uart_putchar(ch);
    }
}

AT(.com_text.hooch_uart0_cli)
static void uart0_cli_rx_isr(uint8_t *buf, uint32_t len)
{
    uint32_t i;

    if (buf == NULL) {
        return;
    }

    for (i = 0; i < len; i++) {
        u16 next = (u16)((s_rx_head + 1) % UART0_CLI_RING_SIZE);
        if (next != s_rx_tail) {
            s_rx_ring[s_rx_head] = buf[i];
            s_rx_head = next;
        }
    }
}

static int uart0_cli_ring_read(u8 *buf, int len)
{
    int cnt = 0;

    if (buf == NULL || len <= 0) {
        return 0;
    }

    while (cnt < len && s_rx_tail != s_rx_head) {
        buf[cnt++] = s_rx_ring[s_rx_tail];
        s_rx_tail = (u16)((s_rx_tail + 1) % UART0_CLI_RING_SIZE);
    }

    return cnt;
}

static void cli_cmd_help(int argc, char **argv)
{
    u32 i;

    (void)argc;
    (void)argv;

    cli_writeln("Commands:");
    for (i = 0; i < sizeof(s_cli_cmds) / sizeof(s_cli_cmds[0]); i++) {
        cli_write("  ");
        cli_write(s_cli_cmds[i].name);
        cli_write(" - ");
        cli_writeln(s_cli_cmds[i].help);
    }
}

static void cli_cmd_log(int argc, char **argv)
{
    if (argc >= 2) {
        if (strcmp(argv[1], "on") == 0) {
            s_log_enabled = true;
            cli_writeln("log: on");
            return;
        }
        if (strcmp(argv[1], "off") == 0) {
            s_log_enabled = false;
            cli_writeln("log: off");
            return;
        }
        if (strcmp(argv[1], "status") == 0) {
            cli_writeln(s_log_enabled ? "log: on" : "log: off");
            return;
        }
    }
    cli_writeln("Usage: log {on|off|status}");
}

#if TUYA_HOME_LAYOUT_EN
static const tuya_layout_t *cli_find_layout(const char *arg)
{
    u32 i;
    const tuya_layout_t *L;

    //支持直接输入序号 0~7
    if (arg[0] >= '0' && arg[0] <= '9' && arg[1] == '\0') {
        return tuya_layout_get((tuya_layout_id_e)(arg[0] - '0'));
    }

    //支持按名称匹配，如 BAR_2KEY / NOBAR_8KEY
    for (i = 0; i < TUYA_LAYOUT_CNT; i++) {
        L = tuya_layout_get((tuya_layout_id_e)i);
        if (L != NULL && strcmp(L->name, arg) == 0) {
            return L;
        }
    }
    return NULL;
}

static void cli_cmd_layout(int argc, char **argv)
{
    const tuya_layout_t *L;
    const tuya_layout_t *cur;
    char line[40];
    u32 i;

    if (argc < 2) {
        cur = tuya_home_layout_current();
        cli_write("current: ");
        cli_writeln((cur != NULL) ? cur->name : "?");
        for (i = 0; i < TUYA_LAYOUT_CNT; i++) {
            L = tuya_layout_get((tuya_layout_id_e)i);
            if (L != NULL) {
                snprintf(line, sizeof(line), "  %u: %s\r\n", (unsigned)i, L->name);
                cli_write(line);
            }
        }
        cli_writeln("Usage: layout <0..7|name>");
        return;
    }

    L = cli_find_layout(argv[1]);
    if (L == NULL) {
        cli_writeln("unknown layout, type 'layout' to list");
        return;
    }

    tuya_home_layout_request(L->id);
    cli_write("layout request: ");
    cli_writeln(L->name);
}

static void cli_cmd_devlayout(int argc, char **argv)
{
    const tuya_layout_t *L;
    const tuya_layout_t *cur;
    char line[48];
    u32 i;

    if (argc < 2) {
        cur = tuya_device_layout_effective();
        cli_write("device layout: ");
        cli_writeln((cur != NULL) ? cur->name : "?");
        for (i = 0; i < TUYA_LAYOUT_CNT; i++) {
            L = tuya_layout_get((tuya_layout_id_e)i);
            if (L != NULL) {
                snprintf(line, sizeof(line), "  %u: %s\r\n", (unsigned)i, L->name);
                cli_write(line);
            }
        }
        cli_writeln("Usage: devlayout <0..7|name>");
        return;
    }

    L = cli_find_layout(argv[1]);
    if (L == NULL) {
        cli_writeln("unknown layout, type 'devlayout' to list");
        return;
    }

    tuya_device_layout_request(L->id);
    cli_write("device layout request: ");
    cli_writeln(L->name);
}
#endif

static void cli_exec_line(char *line)
{
    int argc = 0;
    char *argv[UART0_CLI_ARG_MAX];
    char *p = line;
    u32 i;

    while (*p != '\0' && argc < UART0_CLI_ARG_MAX) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        argv[argc++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
        if (*p != '\0') {
            *p++ = '\0';
        }
    }

    if (argc == 0) {
        return;
    }

    for (i = 0; i < sizeof(s_cli_cmds) / sizeof(s_cli_cmds[0]); i++) {
        if (strcmp(argv[0], s_cli_cmds[i].name) == 0) {
            s_cli_cmds[i].handler(argc, argv);
            return;
        }
    }
    cli_writeln("unknown command, type 'help'");
}

static void cli_feed_char(u8 ch)
{
    if (ch == '\r' || ch == '\n') {
        if (s_line_len > 0) {
            s_line[s_line_len] = '\0';
            cli_exec_line(s_line);
            s_line_len = 0;
        }
    } else if (ch == '\b' || ch == 0x7f) {
        if (s_line_len > 0) {
            s_line_len--;
        }
    } else if (ch >= 0x20 && ch < 0x7f) {
        if (s_line_len < (UART0_CLI_LINE_MAX - 1)) {
            s_line[s_line_len++] = (char)ch;
        }
    }
}

static void uart0_cli_task(void *param)
{
    u8 buf[32];
    int n;
    int i;

    (void)param;

    while (1) {
        n = uart0_cli_ring_read(buf, sizeof(buf));
        for (i = 0; i < n; i++) {
            cli_feed_char(buf[i]);
        }
        os_task_sleep(UART0_CLI_POLL_MS);
    }
}

void hooch_uart0_cli_init(void)
{
    uart_t uart;
    Err_Uart ret;
    u32 old_baud = UART0BAUD;

    s_rx_head = 0;
    s_rx_tail = 0;
    s_line_len = 0;

    memset(&uart, 0, sizeof(uart));
    uart.type   = UART_TYPE_0;
    uart.tx_map = UT0TXMAP_G1_PB3;
    uart.rx_map = UT0RXMAP_G1_PB4;
    uart.baud   = UART0_CLI_BAUD;
    uart.rx_isr = uart0_cli_rx_isr;

    ret = uart_init(&uart);
    if (ret != ERR_UART_SUCCESS) {
        printf("[CLI] uart0 init failed: %d\n", (int)ret);
        return;
    }

    /* 保留原有日志口波特率, 避免影响已经启动的日志输出 */
    if ((old_baud & 0xffffu) != 0) {
        UART0BAUD = old_baud & 0xffffu;
    }

    /* 接管所有 printf 输出, 支持运行时开关日志 */
    my_printf_init(cli_log_putchar);

    if (os_thread_init(&s_cli_thread, "uart0_cli", uart0_cli_task, NULL,
                       s_cli_stack, sizeof(s_cli_stack),
                       UART0_CLI_TASK_PRIORITY, 10) != OS_EOK) {
        printf("[CLI] task init failed\n");
        return;
    }
    os_thread_startup(&s_cli_thread);

    printf("[CLI] uart0 ready (TX=PB3 RX=PB4)\n");
}
