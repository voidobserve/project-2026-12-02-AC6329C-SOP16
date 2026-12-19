/**
 * @file    uart_a.c
 * @brief   主控 UART 串口协议解析、灯控命令分发与状态上报
 * @depend  uart_cmd.h、led_strand_effect.h
 */

/* ============================================================================
 * 系统头文件
 * ============================================================================ */
#include "system/app_core.h"
#include "system/includes.h"
#include "server/server_core.h"
#include "app_config.h"
#include "app_action.h"
#include "os/os_api.h"
#include "btcontroller_config.h"
#include "btctrler/btctrler_task.h"
#include "config/config_transport.h"
#include "btstack/avctp_user.h"
#include "btstack/btstack_task.h"
#include "bt_common.h"
#include "rcsp_bluetooth.h"
#include "rcsp_user_update.h"
#include "app_charge.h"
#include "app_chargestore.h"
#include "app_power_manage.h"
#include "app_comm_bt.h"
#include "app_main.h"
#include "led_strand_effect.h"
#include "uart_cmd.h"

/* ============================================================================
 * 宏定义
 * ============================================================================ */
#define UART_DEV_USAGE_TEST_SEL 2 //uart_dev.c api接口使用方法选择
//  选择1  串口中断回调函数推送事件，由事件响应函数接收串口数据
//  选择2  由task接收串口数据

#define UART_DEV_TEST_MULTI_BYTE                                               \
    1 //uart_dev.c 读写多个字节api / 读写1个字节api 选择

#define UART_CBUF_SIZE 0x100 // UART缓冲区大小
#define UART_FRAM_SIZE                                                         \
    0x100 // 单次数据包最大值(每次cbuf缓存达到fram或串口收到一次数据, 就会起一次中断)
#define UART_PACKET_MAX_SIZE 32 // 单帧解包缓冲上限，须不小于最大帧的 LEN+3

/* ============================================================================
 * 外部变量声明
 * ============================================================================ */
extern fc_effect_t fc_effect;   // 幻彩灯串效果数据
extern volatile u8 pair_index;  // 配对索引
extern u16 dingshi_cnt;         // 定时计数器
extern uint16_t pair_cnt;        // 433 配对窗口计时（10ms 步进）
extern volatile u8 enable_pair; // 配对使能标志

/* ============================================================================
 * 外部函数声明 - 系统函数
 * ============================================================================ */
extern void printf_buf(u8 *buf, u32 len);
extern void ble_send_user_data(u8 *buffer, u8 buffer_size);
extern void app_effect_collections(u8 key_v);
extern void save_user_data_area3(void);
extern uint8_t sound_handle(void);

/* ============================================================================
 * 外部函数声明 - RF433相关
 * ============================================================================ */
extern void fb_rf433_music_on_off(uint8_t on_off);
extern void aws_pixels_dynamic_mode_change(u8 dir);
extern void rf433_reset_mode(void);
extern void rf433_color_switch(void);
extern void rf433_rgbw_switch(void);
extern void rf433_speed_adjust(void);
extern void rf433_bright_adjust(void);

/* ============================================================================
 * 外部函数声明 - 遥控灯效控制
 * ============================================================================ */
extern void aws_pixels_static_mode_change(u8 dir);
extern void bright_sub(void);
extern void bright_plus(void);
extern void speed_fast(void);
extern void speed_slow(void);
extern void soft_turn_off_lights(void);
extern void soft_turn_on_the_light(void);

/* ============================================================================
 * 外部函数声明 - LED效果相关
 * ============================================================================ */
extern void rgbw_app_effect_collections(u8 index);
extern void rgbw_set_mutil_color(u8 index, u32 color);
extern void WS2812FX_setBrightness(u8 brightness);
extern void rf433_pixel_color_bright_up(void);
extern void rf433_pixel_color_bright_down(void);
extern void rf433_rgbw_color_bright_up(void);
extern void rf433_rgbw_color_bright_down(void);
extern void rf433_pair_reset(void);

/* ============================================================================
 * 静态变量定义
 * ============================================================================ */
static u8 devBuffer_static[UART_CBUF_SIZE]
    __attribute__((aligned(4))); // DMA内存缓冲区
static u8 uart_print_buffer[256] __attribute__((aligned(4)));

struct _cmd_string_item_t
{
    uint32_t index;
    const char *string;
};
/* 段落说明（MT2110 两路幻彩）：
 *   段1 = LEDC0 那一路（PA7）：当前跑七配色频谱动画，关闭七配色频谱动画开关
 *         （USER_SEG1_ANIM_ENABLE）时回退旧版频谱；
 *   段2 = LEDC1 那一路（PA8）：情景/静态/音乐。
 * 命令显示名只写“段1/段2”角色，每段颗数由板级 USER_WS2812_SEGMENT_*_LEN 决定。 */
static const struct _cmd_string_item_t rx_cmd_string_table[] = {
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_STANDBY, "状态灯:待机(黄)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_BT, "状态灯:蓝牙(蓝闪)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_BT_HOST, "状态灯:蓝牙主机(蓝紫跳)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_BT_SLAVE, "状态灯:蓝牙从机(蓝青跳)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_USB, "状态灯:U盘(红)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_USB_HOST, "状态灯:U盘主机(红闪)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_USB_SLAVE, "状态灯:U盘从机(红青跳)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_AUX, "状态灯:AUX(绿)"},
    {(UART_CMD_STATUS_LED << 8) | UART_STATUS_SUBCMD_BT_CONNECTED, "状态灯:蓝牙连接(蓝)"},

    {(UART_CMD_ENERGY_FRAME << 8) | 0x00, "能量帧"},
    {(UART_CMD_ENERGY_FRAME << 8) | 0xFF, "能量帧"},

    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_RESET, "恢复默认灯光"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_FORCE_ON, "强制开幻彩"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_FORCE_OFF, "强制关幻彩"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_TOGGLE_ALL, "幻彩总开关切换"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_RGB_ON, "开七彩(段0)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_RGB_OFF, "关七彩(段0)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_RGB_TOGGLE, "七彩开关切换(段0)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_LONG_MODE_NEXT, "段2模式下一档"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SPEED_ADJUST, "速度循环调节"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SHORT_STYLE_NEXT, "段1频谱下一款"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_BRIGHT_ADJUST, "亮度倍率循环调节"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_POWER_OFF, "总关机(全局)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_POWER_ON, "总开机(全局)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SELECT_RGB, "选择七彩(预留)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SELECT_SPECTRUM, "选择幻彩(预留)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_EFFECT_NEXT, "切换效果(清定时)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_STATIC_COLOR_NEXT, "段2静态色下一款"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_PAIR_ENTER, "进入433配对(全局)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_ON, "打开白光灯模式"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_OFF, "关闭白光灯模式"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_TOGGLE, "开关切换白光灯模式"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_LEVEL_SET, "白光级数设置"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_LEVEL_DOWN, "白光级数减"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_WHITE_LEVEL_UP, "白光级数加"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SHORT_SWITCH, "段1开关切换"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_LONG_SWITCH, "段2开关切换"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_LONG_MODE_PREV, "段2模式上一档"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_LONG_MODE_FORWARD,
     "段2模式下一档(前进)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_STATIC_COLOR_PREV, "段2静态色上一款"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_STATIC_COLOR_FORWARD,
     "段2静态色下一款(前进)"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_BRIGHT_UP, "亮度倍率加"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_BRIGHT_DOWN, "亮度倍率减"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SPEED_UP, "速度加快"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_SUBCMD_SPEED_DOWN, "速度减慢"},
};
static const struct _cmd_string_item_t tx_cmd_string_table[] = {
    {UART_CMD_KEY_REPORT << 8, "RF433按键"},

    {(UART_CMD_LED_CONTROL << 8) | UART_LED_RESP_PAIR_SUCCESS, "433配对成功"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_RESP_WHITE_POWER, "白光开关状态"},
    {(UART_CMD_LED_CONTROL << 8) | UART_LED_RESP_WHITE_LEVEL, "白光级数状态"},

    {(UART_CMD_ENERGY_REQUEST << 8) | UART_ENERGY_REQUEST_OFF, "关闭能量传输"},
    {(UART_CMD_ENERGY_REQUEST << 8) | UART_ENERGY_REQUEST_ON, "开启能量传输"},
};

/* ============================================================================
 * 全局变量定义
 * ============================================================================ */
const uart_bus_t *uart_bus_a = NULL; // UART总线句柄
u8 uart_rx_flag = 1;                 // UART接收标志
u8 _rx_buf[300];                     // UART接收缓冲区
u8 _rx_len = 0;                      // UART接收数据长度
uint16_t music_adc = 0;              // 最近一帧能量帧（0x04）的原始能量值
u8 rgbw_ctrl_f = 0;                  // RGBW控制标志
u8 color_ctrl_f = 0;                 // 颜色控制标志

/* ============================================================================
 * 函数声明
 * ============================================================================ */
u16 uart_a_send_api(uint8_t *data, u16 len);
uint32_t uart_decode_packet(uint8_t *buffer, uint32_t len, uint8_t *out_packet,
                            uint32_t *out_len);
void uart_key_handle(uint8_t *buffer, uint32_t len);

/* ============================================================================
 * 工具函数
 * ============================================================================ */

/**
 * @brief 生成校验码 (累加和算法)
 * @param cmd 命令缓冲区指针
 * @param len 数据长度
 * @return 校验码 (失败返回0xFF)
 */
u8 creat_crc(u8 *cmd, u16 len)
{
    if (cmd == NULL || len == 0)
        return 0xFF;

    u32 sum = 0;
    for (u8 i = 0; i < len - 1; i++) {
        sum += cmd[i];
    }
    // 校验码取低8位
    return (sum & 0xff);
}

/**
 * @brief 获取最近一帧能量帧（0x04）的原始能量值
 *
 * uart_key_handle() 收到能量帧时更新 music_adc，供声控频谱读取。
 * @return 最近一帧能量帧的原始 16 位能量值；尚未收到过时为 0
 */
uint16_t get_music_adc(void)
{
    return music_adc;
}

/* ============================================================================
 * UART底层驱动函数
 * ============================================================================ */

/**
 * @brief UART接收处理函数
 */
void uart_rx_handler_a(void)
{
#if (UART_DEV_USAGE_TEST_SEL == 1)
    u8 len;

    if (uart_bus_a) {
        len = uart_bus_a->read(_rx_buf, UART_FRAM_SIZE, 0); //全部收齐
        _rx_len = len;
        USER_DEBUG_PRINTF("[UART_APP]uart_rx:");
        put_buf(_rx_buf, _rx_len);
        if (len > UART_FRAM_SIZE) {
            len = 0;
            USER_DEBUG_PRINTF("uart overflow\n");
        }

        uart_rx_flag = 1;
    }
#endif
}

#if (UART_DEV_USAGE_TEST_SEL == 1)
/**
 * @brief UART中断回调函数
 * @param ut_bus UART总线句柄
 * @param status 中断状态
 */
static void user_uart_isr_cb(void *ut_bus, u32 status)
{
    struct sys_event e;

    if (status == UT_RX || status == UT_RX_OT) {
#if FLOW_CONTROL
        uart1_flow_ctl_rts_suspend();
#endif
        e.type = SYS_DEVICE_EVENT;
        e.arg = (void *)DEVICE_EVENT_FROM_BOARD_UART;
        e.u.dev.event = 0;
        e.u.dev.value = 0;
        sys_event_notify(&e);
    }
}
#elif (UART_DEV_USAGE_TEST_SEL == 2)
#if USER_DEBUG_LOG_ENABLE
/**
 * @brief 格式化并打印UART数据缓冲区及其对应的协议命令名称
 * @param tag 日志标签，用于标识UART收发方向或数据类型
 * @param buffer 待读取并打印的数据缓冲区
 * @param size buffer中待打印的有效字节数
 * @param flags 命令标志：bit31置位表示接收命令，bit30置位表示发送命令，
 *              低16位由协议的命令字节组成；0表示仅打印原始缓冲区
 * @note 输出格式包含标签、有效数据长度和十六进制字节；
 *       若flags中未找到对应命令，则在末尾标记为未知命令
 */
static void uart_buffer_print(uint8_t *tag, uint8_t *buffer, uint32_t size,
                              uint32_t flags)
{
    uint32_t offset = 0;
    uint32_t temp_len = sizeof(uart_print_buffer);
    uint32_t i;
    uint16_t cmd_index = (uint16_t)(flags & 0xFFFF);

    memset(uart_print_buffer, 0, temp_len);
    snprintf(uart_print_buffer, temp_len,
             "[\e[32m\e[1m%s\e[0m] Buffer[\e[32m\e[1m%d\e[0m]: ", tag, size);
    offset = strlen(uart_print_buffer);
    for (i = 0; i < size; i++) {
        if (temp_len - offset <= 3)
            break;
        snprintf(uart_print_buffer + offset, temp_len - offset, "%02x ",
                 buffer[i]);
        offset += 3;
    }

    if (flags & 0x80000000) {
        // 低 16 位为 CMD+子命令，查接收命令名表
        for (i = 0; i < ARRAY_SIZE(rx_cmd_string_table); i++) {
            if (rx_cmd_string_table[i].index == cmd_index) {
                USER_DEBUG_PRINTF("%s <<< \e[31m\e[1m%s\e[0m\n",
                                  uart_print_buffer,
                                  rx_cmd_string_table[i].string);
                goto __finished;
            }
        }
    } else if (flags & 0x40000000) {
        // 低 16 位为 CMD+子命令，查发送命令名表
        // 433 键值上报的 DATA[0] 是变化键值，表里只登记基址，这里按顶层码兜底
        if ((cmd_index >> 8) == UART_CMD_KEY_REPORT) {
            USER_DEBUG_PRINTF("%s >>> \e[33m\e[1m%s\e[0m\n", uart_print_buffer,
                              "RF433按键");
            goto __finished;
        }
        for (i = 0; i < ARRAY_SIZE(tx_cmd_string_table); i++) {
            if (tx_cmd_string_table[i].index == cmd_index) {
                USER_DEBUG_PRINTF("%s >>> \e[33m\e[1m%s\e[0m\n",
                                  uart_print_buffer,
                                  tx_cmd_string_table[i].string);
                goto __finished;
            }
        }
    }

    if (flags == 0)
        USER_DEBUG_PRINTF("%s\n", uart_print_buffer);
    else
        USER_DEBUG_PRINTF("%s !!! UNKNOW CMD\n", uart_print_buffer);

__finished:
    return;
}
#endif

static void uart_u_task(void *arg)
{
    const uart_bus_t *uart_bus = arg;
    int ret;
    u32 uart_rxcnt = 0;
    uint8_t *rx_ptr = NULL;
    uint8_t packet[UART_PACKET_MAX_SIZE];
    uint32_t packet_len = 0;

    USER_DEBUG_PRINTF("uart_u_task start\n");
    while (1) {
#if !UART_DEV_TEST_MULTI_BYTE
        //uart_bus->getbyte()在尚未收到串口数据时会pend信号量，挂起task，直到UART_RX_PND或UART_RX_OT_PND中断发生，post信号量，唤醒task
        ret = uart_bus->getbyte(&uart_rxbuf[0], 0);
        if (ret) {
            uart_rxcnt = 1;
            USER_DEBUG_PRINTF("get_byte: %02x\n", uart_rxbuf[0]);
            uart_bus->putbyte(uart_rxbuf[0]);
        }
#else
        //uart_bus->read()在尚未收到串口数据时会pend信号量，挂起task，直到UART_RX_PND或UART_RX_OT_PND中断发生，post信号量，唤醒task
        uart_rxcnt = uart_bus->read(_rx_buf, UART_CBUF_SIZE, 0);
        if (uart_rxcnt) {
#if USER_DEBUG_LOG_ENABLE
            // uart_buffer_print("UART_RX", _rx_buf, uart_rxcnt, 0);
#endif

            uint8_t *rx_ptr = _rx_buf;
            uint32_t less_len = 0;
            while (uart_rxcnt > 0) {
                less_len =
                    uart_decode_packet(rx_ptr, uart_rxcnt, packet, &packet_len);
                if (less_len == (uint32_t)-1)
                    break;
                rx_ptr += (uart_rxcnt - less_len);
                uart_rxcnt -= (uart_rxcnt - less_len);

#if USER_DEBUG_LOG_ENABLE
                // uart_buffer_print("UART_RX_PACKET", packet, packet_len, 0);
#endif
                uart_key_handle(packet, packet_len);
            }
        }
    }
#endif
    }
#endif

/**
 * @brief UART初始化函数
 * @param baud 波特率
 * @return 初始化结果 (1-成功, 0-失败)
 */
int ct_uart_init_a(u32 baud)
{
    struct uart_platform_data_t u_arg = {0};
    //  u_arg.tx_pin = IO_PORT_DP;
    //  u_arg.rx_pin = IO_PORT_DM;
    u_arg.tx_pin = IO_PORTB_06;
    u_arg.rx_pin = IO_PORTB_07;
    u_arg.rx_cbuf = devBuffer_static;
    u_arg.rx_cbuf_size = UART_CBUF_SIZE;
    u_arg.frame_length = 0xFFFFFFFF;
    u_arg.rx_timeout = 5; //ms
#if (UART_DEV_USAGE_TEST_SEL == 2)
    u_arg.isr_cbfun = NULL; // 方式2采用线程查询方式，不需要中断回调推送消息
#else
        u_arg.isr_cbfun = user_uart_isr_cb;
#endif
    u_arg.baud = baud;
    u_arg.is_9bit = 0;

    uart_bus_a = uart_dev_open(&u_arg);

    if (uart_bus_a != NULL) {
        USER_DEBUG_PRINTF("uart_dev_open() success\n");
#if (UART_DEV_USAGE_TEST_SEL == 2)
        os_task_create(uart_u_task, (void *)uart_bus_a, 31, 512, 0,
                       "uart_u_task");
#endif
        return 1;
    }
    return 0;
}

/**
 * @brief UART发送API函数
 * @param data 发送数据指针
 * @param len 数据长度
 * @return 发送的数据长度
 */
u16 uart_a_send_api(uint8_t *data, u16 len)
{
    if (uart_bus_a) {
#if USER_DEBUG_LOG_ENABLE
        uart_buffer_print("UART_TX_PACKET", data, len,
                          0x40000000 | ((data[2] << 8) & 0xFF00) |
                              ((data[3]) & 0xFF));
#endif
        uart_bus_a->write(data, len);
    }
    return len;
}

/* ============================================================================
 * 协议处理函数
 * ============================================================================ */

/**
 * @brief 从接收缓冲中解析一帧主控 UART 数据
 *
 * 从 buffer 起跳过非帧头、超长或 CRC 错误的字节，直到找到一帧完整且校验
 * 正确的帧；找到后拷贝到 out_packet 并返回本帧之后剩余未处理的字节数。
 * 帧格式为 EA | LEN | CMD | DATA[LEN-1] | CRC，整帧长度为 LEN+3。
 * @param buffer 接收缓冲起始指针
 * @param len 本次接收缓冲中的有效字节数
 * @param out_packet 输出缓冲，调用方保证至少 UART_PACKET_MAX_SIZE 字节
 * @param out_len 输出：本帧总字节数（LEN+3）
 * @return 本帧之后剩余字节数；缓冲不足一帧或找不到完整有效帧时返回 (uint32_t)-1
 * @note 输出缓冲只写本帧的 LEN+3 字节；调用方按返回值推进接收指针。
 */
uint32_t uart_decode_packet(uint8_t *buffer, uint32_t len, uint8_t *out_packet,
                            uint32_t *out_len)
{
    uint32_t data_len;
    uint8_t crc;

__restart:
    if (len < 5)
        return (uint32_t)-1; // 无效数据包，完结

    if (buffer[0] != UART_FRAME_HEAD) {
        buffer++;
        len--;
        goto __restart;
    }

    data_len = buffer[1];
    if (data_len + 3 >
        UART_PACKET_MAX_SIZE) // 超长帧直接丢弃并继续找下一个 0xEA
    {
        buffer++;
        len--;
        goto __restart;
    }
    if (len < data_len + 3)
        return (uint32_t)-1; // 无效数据包，完结

    crc = creat_crc(buffer, data_len + 3);
    if (crc != buffer[data_len + 2]) {
        buffer++;
        len--;
        goto __restart;
    }

    memset(out_packet, 0, data_len + 3);
    memcpy(out_packet, buffer, data_len + 3);
    *out_len = data_len + 3;

    return len - (data_len + 3); // 返回剩余长度
}

/**
 * @brief 主控 UART 帧解析与命令分发
 *
 * 帧格式：[EA] [LEN] [CMD] [DATA...] [CRC]，LEN = 1 + DATA 字节数，整帧长度
 * 为 LEN+3。正常接收路径的 CRC 已由 uart_decode_packet() 校验，本函数只校验
 * 帧头与 LEN/传入长度一致，不重复校验 CRC（PC_SERIAL_DEBUG 的合成帧依赖这点）。
 * @param buffer 指向一帧数据起始（帧头 0xEA）
 * @param len 帧总字节数，必须等于 LEN+3
 * @note 灯控子命令只在总开关 ON 时执行并请求延时保存；总关机/总开机/配对属
 *       于全局命令，不受总开关限制。
 */
void uart_key_handle(uint8_t *buffer, uint32_t len)
{
    uint8_t level;

    /* 最小帧：帧头(1) + LEN(1) + CMD(1) + 至少 1 字节 DATA + CRC(1) = 5 字节；
       LEN 必须等于传入帧长 - 3 */
    if (buffer == NULL || len < 5 || buffer[0] != UART_FRAME_HEAD)
        return;
    if (len != (uint32_t)buffer[1] + 3)
        return;

    // 入口已确认帧头，这里按顶层命令码分发
    if (buffer[0] == UART_FRAME_HEAD) {
#if USER_DEBUG_LOG_ENABLE
        if (buffer[2] != UART_CMD_ENERGY_FRAME) {
            // 非能量帧：打印完整帧，并查表带出命令名
            uart_buffer_print("UART_RX_PACKET", buffer, len,
                              0x80000000 | ((buffer[2] << 8) & 0xFF00) |
                                  ((buffer[3]) & 0xFF));
        }
#endif

        if (buffer[2] == UART_CMD_LED_CONTROL) // 灯控命令（0x05）
        {
            // 设备开启状态下的命令处理
            if (fc_effect.on_off_flag == DEVICE_ON) {
                switch (buffer[3]) {
                case UART_LED_SUBCMD_RESET: // 恢复默认灯光
                    rf433_reset_mode();
                    break;

                case UART_LED_SUBCMD_FORCE_ON: // 强制开幻彩（段1+段2）
                    fc_effect.led_on_off_flag = DEVICE_ON;
                    fc_effect.led1_on_off_flag = DEVICE_ON;
                    color_ctrl_f = 1;
                    break;

                case UART_LED_SUBCMD_FORCE_OFF: // 强制关幻彩（段1+段2）
                    fc_effect.led_on_off_flag = DEVICE_OFF;
                    fc_effect.led1_on_off_flag = DEVICE_OFF;
                    break;

                case UART_LED_SUBCMD_TOGGLE_ALL: // 幻彩总开关切换（遥控）
                    rf433_color_switch();
                    break;

                case UART_LED_SUBCMD_RGB_ON: // 开七彩（段0）
                    fc_effect.rgbw_on_off_flag = DEVICE_ON;
                    rgbw_ctrl_f = 1;
                    color_ctrl_f = 0;
                    break;

                case UART_LED_SUBCMD_RGB_OFF: // 关七彩（段0）
                    fc_effect.rgbw_on_off_flag = DEVICE_OFF;
                    break;

                case UART_LED_SUBCMD_RGB_TOGGLE: // 七彩开关切换（段0，遥控）
                    rf433_rgbw_switch();
                    break;

                case UART_LED_SUBCMD_LONG_MODE_NEXT: // 段2模式下一档（全部动态模式循环）
                    if (fc_effect.on_off_flag == DEVICE_ON) {
                        color_ctrl_f = 0;
                        aws_pixels_dynamic_mode_change(CHANGE_DIR_FORWARD);
                    }
                    break;

                case UART_LED_SUBCMD_SPEED_ADJUST: // 速度循环调节
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        rf433_speed_adjust();
                    break;

                case UART_LED_SUBCMD_SHORT_STYLE_NEXT: // 段1频谱下一款
                    mid_spectrum_style_next();
                    USER_DEBUG_PRINTF("mid spectrum style = %d\n",
                                      mid_spectrum_get_style());
                    break;

                case UART_LED_SUBCMD_BRIGHT_ADJUST: // 亮度倍率循环调节
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        rf433_bright_adjust();
                    break;

                case UART_LED_SUBCMD_SELECT_RGB: // 选择 RGB（预留）
                case UART_LED_SUBCMD_SELECT_SPECTRUM: // 选择幻彩（预留）
                    // 预留功能，当前为空实现
                    break;

                case UART_LED_SUBCMD_EFFECT_NEXT: // 段2模式下一档并清定时
                    dingshi_cnt = 0;
                    aws_pixels_dynamic_mode_change(CHANGE_DIR_FORWARD);
                    break;

                case UART_LED_SUBCMD_STATIC_COLOR_NEXT: // 段2静态色下一款
                    dingshi_cnt = 0;
                    aws_pixels_static_mode_change(CHANGE_DIR_FORWARD);
                    break;

                case UART_LED_SUBCMD_WHITE_ON: // 白光开
                    user_ex_white_light_set_power(1);
                    uart_update_current_white_light_power(
                        user_ex_white_light_get_power());
                    break;

                case UART_LED_SUBCMD_WHITE_OFF: // 白光关
                    user_ex_white_light_set_power(0);
                    uart_update_current_white_light_power(
                        user_ex_white_light_get_power());
                    break;

                case UART_LED_SUBCMD_WHITE_TOGGLE: // 白光开关切换
                    user_ex_white_light_switch_power();
                    uart_update_current_white_light_power(
                        user_ex_white_light_get_power());
                    break;

                case UART_LED_SUBCMD_WHITE_LEVEL_SET: // 白光级数设置（1~WHITE_LIGHT_MAX_LEVEL）
                    if (len >= 6) {
                        level = buffer[4];
                        if (level < 1)
                            level = 1;
                        if (level > WHITE_LIGHT_MAX_LEVEL)
                            level = WHITE_LIGHT_MAX_LEVEL;
                        user_ex_white_light_set_level(level);
                    }
                    uart_update_current_white_light_level(
                        user_ex_white_light_get_level());
                    break;

                case UART_LED_SUBCMD_WHITE_LEVEL_DOWN: // 白光级数减
                    user_ex_white_light_set_level(
                        user_ex_white_light_get_level() > 1
                            ? user_ex_white_light_get_level() - 1
                            : 1);
                    uart_update_current_white_light_level(
                        user_ex_white_light_get_level());
                    break;

                case UART_LED_SUBCMD_WHITE_LEVEL_UP: // 白光级数加
                    user_ex_white_light_set_level(
                        user_ex_white_light_get_level() < WHITE_LIGHT_MAX_LEVEL
                            ? user_ex_white_light_get_level() + 1
                            : WHITE_LIGHT_MAX_LEVEL);
                    uart_update_current_white_light_level(
                        user_ex_white_light_get_level());
                    break;

                case UART_LED_SUBCMD_SHORT_SWITCH: // 段1单独开关切换
                    fc_effect.led_on_off_flag =
                        (fc_effect.led_on_off_flag == DEVICE_ON) ? DEVICE_OFF
                                                                 : DEVICE_ON;
                    break;

                case UART_LED_SUBCMD_LONG_SWITCH: // 段2单独开关切换
                    fc_effect.led1_on_off_flag =
                        (fc_effect.led1_on_off_flag == DEVICE_ON) ? DEVICE_OFF
                                                                  : DEVICE_ON;
                    break;

                case UART_LED_SUBCMD_LONG_MODE_PREV: // 段2模式上一档
                    aws_pixels_dynamic_mode_change(CHANGE_DIR_BACKWARD);
                    break;

                case UART_LED_SUBCMD_LONG_MODE_FORWARD: // 段2模式下一档
                    aws_pixels_dynamic_mode_change(CHANGE_DIR_FORWARD);
                    break;

                case UART_LED_SUBCMD_STATIC_COLOR_PREV: // 段2静态色上一款
                    aws_pixels_static_mode_change(CHANGE_DIR_BACKWARD);
                    break;

                case UART_LED_SUBCMD_STATIC_COLOR_FORWARD: // 段2静态色下一款
                    aws_pixels_static_mode_change(CHANGE_DIR_FORWARD);
                    break;

                case UART_LED_SUBCMD_BRIGHT_UP: // 亮度倍率加
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        bright_plus();
                    break;

                case UART_LED_SUBCMD_BRIGHT_DOWN: // 亮度倍率减
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        bright_sub();
                    break;

                case UART_LED_SUBCMD_SPEED_UP: // 速度加快
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        speed_fast();
                    break;

                case UART_LED_SUBCMD_SPEED_DOWN: // 速度减慢
                    if (fc_effect.on_off_flag == DEVICE_ON)
                        speed_slow();
                    break;

                default:
                    break;
                }

                save_user_data_area3(); // 保存设置到Flash
            }

            // 全局命令处理 (不受设备开关状态限制)
            switch (buffer[3]) {
            case UART_LED_SUBCMD_POWER_OFF: // 总关机（全局）
                soft_turn_off_lights();
                ble_module_enable(0);
                break;

            case UART_LED_SUBCMD_POWER_ON: // 总开机（全局）
                soft_turn_on_the_light();
                ble_module_enable(1);
                break;

            case UART_LED_SUBCMD_PAIR_ENTER: // 进入 433 配对（全局）
                USER_DEBUG_PRINTF("遥控配对");
                enable_pair = 1;
                pair_cnt = 0;
                rf433_pair_reset(); // 每次进入配对窗口都从第 1 帧重新计数
                if (pair_index == 0) {
                    // 初值 0 按第 1 槽处理；成功后由 rf433_key_event_deal() 轮换到 2
                    pair_index = 1;
                }
                break;

            default:
                break;
            }
        } else if (buffer[2] == UART_CMD_ENERGY_FRAME) // 能量帧（0x04）
        {
            if (len < 6) {
                // 需要 2 字节能量数据（hi lo）
                return;
            }
            music_adc = buffer[3] << 8 | buffer[4];
            /* 2110：只有真正的能量帧才刷新中间段频谱 */
            mid_music_update(music_adc);
#if USER_DEBUG_LOG_ENABLE
            {
                /* 能量帧调试：在 0x04 处理完成后每帧打印，带出旧档位、AGC 参考和新目标，
                   便于按真实 80ms 帧率核对 AGC/平滑/回落；调试时打开，平时关闭。 */
                static uint32_t dbg_energy_cnt = 0;
                uint16_t target_q10;

                dbg_energy_cnt++;
                /* 能量帧的 hi 字节不固定，传 flags=0 只打印原始帧，避免被误标 UNKNOW CMD */
                uart_buffer_print("UART_RX_0x04", buffer, len, 0);
#if USER_SEG1_ANIM_ENABLE
                /* 新七配色：AGC 目标由 mid_music_update() 算好；旧档位 level 只作日志/旧回退对照 */
                target_q10 = mid_energy_target_q10;
#else
                target_q10 = (uint16_t)(((uint32_t)mid_music_level * 1024u) /
                                        MID_SPEC_FULL_LEVEL);
#endif
                if (target_q10 > 1024u) {
                    target_q10 = 1024u;
                }
                USER_DEBUG_PRINTF(
                    "UART_0x04 n=%u adc=%u level=%u ref=%u target=%u len=%u\n",
                    (unsigned)dbg_energy_cnt, (unsigned)music_adc,
                    (unsigned)mid_music_level, (unsigned)mid_energy_agc_ref,
                    (unsigned)target_q10,
                    (unsigned)len);
            }
#endif
        } else if (buffer[2] == UART_CMD_STATUS_LED) {
            /* 状态灯命令（0x01）：只控制段0 RGB，子命令在 DATA[0]；
               0x1D 待机=黄、0x1E 蓝牙=蓝闪、0x1F 蓝牙主机=蓝紫跳、
               0x20 蓝牙从机=蓝青跳、0x21 U盘=红、0x22 U盘主机=红闪、
               0x23 U盘从机=红青跳、0x24 AUX=绿、0x25 蓝牙已连接=蓝。
               完整帧说明见 docs/reference/串口协议.md。 */
            if (fc_effect.on_off_flag == DEVICE_ON) {
                fc_effect.rgbw_on_off_flag =
                    DEVICE_ON; // 状态灯要出光，先打开段0输出门控
                switch (buffer[3]) {
                case UART_STATUS_SUBCMD_STANDBY: // 待机状态 - 黄色
                    fc_effect.rgbw.r = 255;
                    fc_effect.rgbw.g = 255;
                    fc_effect.rgbw.b = 0;
                    fc_effect.custom_index = 10;
                    break;

                case UART_STATUS_SUBCMD_BT: // 蓝牙状态 - 闪烁蓝色
                    rgbw_set_mutil_color(0, BLUE);
                    rgbw_set_mutil_color(1, BLACK);
                    fc_effect.rgbw_scene.c_n = 2;
                    fc_effect.custom_index = 11;
                    break;

                case UART_STATUS_SUBCMD_BT_HOST: // 蓝牙主机 - 蓝紫跳变
                    rgbw_set_mutil_color(0, BLUE);
                    rgbw_set_mutil_color(1, MAGENTA);
                    fc_effect.rgbw_scene.c_n = 2;
                    fc_effect.custom_index = 11;
                    break;

                case UART_STATUS_SUBCMD_BT_SLAVE: // 蓝牙从机 - 蓝青跳变
                    rgbw_set_mutil_color(0, BLUE);
                    rgbw_set_mutil_color(1, CYAN);
                    fc_effect.rgbw_scene.c_n = 2;
                    fc_effect.custom_index = 11;
                    break;

                case UART_STATUS_SUBCMD_USB: // U盘状态 - 红色
                    fc_effect.rgbw_on_off_flag = DEVICE_ON;
                    fc_effect.rgbw.r = 255;
                    fc_effect.rgbw.g = 0;
                    fc_effect.rgbw.b = 0;
                    fc_effect.custom_index = 10; //静态
                    break;

                case UART_STATUS_SUBCMD_USB_HOST: // U盘主机 - 红跳变
                    rgbw_set_mutil_color(0, RED);
                    rgbw_set_mutil_color(1, BLACK);
                    fc_effect.rgbw_scene.c_n = 2;
                    fc_effect.custom_index = 11;
                    break;

                case UART_STATUS_SUBCMD_USB_SLAVE: // U盘从机 - 红青跳变
                    rgbw_set_mutil_color(0, RED);
                    rgbw_set_mutil_color(1, CYAN);
                    fc_effect.rgbw_scene.c_n = 2;
                    fc_effect.custom_index = 11;
                    break;

                case UART_STATUS_SUBCMD_AUX: // AUX状态 - 绿色
                    fc_effect.rgbw.r = 0;
                    fc_effect.rgbw.g = 255;
                    fc_effect.rgbw.b = 0;
                    fc_effect.custom_index = 10;
                    break;

                case UART_STATUS_SUBCMD_BT_CONNECTED: // 蓝牙已连接 - 蓝色
                    fc_effect.rgbw.r = 0;
                    fc_effect.rgbw.g = 0;
                    fc_effect.rgbw.b = 255;
                    fc_effect.custom_index = 10;
                    break;

                default:
                    goto __finished;
                    break;
                }

                fc_effect.b = USER_BRIGHTNESS_MAX;
                WS2812FX_setBrightness(fc_effect.b);
                aws_rgb_mode_update(0);
            }
        }
    }
__finished:
    /* 段2 音乐触发更新：仅 music_flag==1 时生效；段1 由能量帧分支直接调用
       mid_music_update()，不经过这里 */
    sound_handle();
}

/* ============================================================================
 * 串口上报函数（灯控 → 主控）
 * ============================================================================ */

/**
 * @brief 发送 433 配对状态上报（灯控命令 0x05 的子命令 0x12）
 * @param key_vv 配对状态子命令码；当前调用传 UART_LED_RESP_PAIR_SUCCESS
 *               （0x12 = 配对成功）
 */
void fb_pair_state(uint8_t key_vv)
{
    uint8_t fb_433_buf[5];
    fb_433_buf[0] = UART_FRAME_HEAD;          // 帧头
    fb_433_buf[1] = 0x02;                     // LEN：1 字节 CMD 子命令 + 1 字节状态
    fb_433_buf[2] = UART_CMD_LED_CONTROL;     // 灯控命令（0x05）
    fb_433_buf[3] = key_vv;                   // 配对状态子命令码（0x12=配对成功）
    fb_433_buf[4] = creat_crc(fb_433_buf, 5); // CRC

    uart_a_send_api(fb_433_buf, 5);
}

/**
 * @brief 发送 433 键值上报（0x03）
 * @param key_vv 433 键值：短按原值，长按按位或 0x01，持续按按位或 0x02
 * @note 本机不解释键值含义；主控收到后再回发 0x05 灯控命令
 */
void fb_rf433_key_value(uint8_t key_vv)
{
    uint8_t fb_433_buf[5];
    fb_433_buf[0] = UART_FRAME_HEAD;          // 帧头
    fb_433_buf[1] = 0x02;                     // LEN：1 字节 CMD + 1 字节键值
    fb_433_buf[2] = UART_CMD_KEY_REPORT;      // 433 键值上报（0x03）
    fb_433_buf[3] = key_vv;                   // 按键值
    fb_433_buf[4] = creat_crc(fb_433_buf, 5); // CRC

    uart_a_send_api(fb_433_buf, 5);
}

/**
 * @brief 发送能量传输请求（0x06 01/00）
 * @param on_off 0=关闭能量传输，1=开启能量传输
 * @note 只应由 uart_energy_sync() 调用；切情景/分闸等路径不要直接调用，
 *       否则会把段1 的能量断掉。
 */
void fb_rf433_music_on_off(uint8_t on_off)
{
    uint8_t fb_433_buf[5];
    fb_433_buf[0] = UART_FRAME_HEAD;          // 帧头
    fb_433_buf[1] = 0x02;                     // LEN：1 字节 CMD + 1 字节开关值
    fb_433_buf[2] = UART_CMD_ENERGY_REQUEST;  // 能量传输请求（0x06）
    fb_433_buf[3] = on_off;                   // 01=开启，00=关闭
    fb_433_buf[4] = creat_crc(fb_433_buf, 5); // CRC

    uart_a_send_api(fb_433_buf, 5);
}

/**
 * @brief 当前是否需要主控持续发送能量帧（0x04）
 *
 * MT2110 的段1固定跑频谱，整机开机期间一直需要能量；段2 是情景还是音乐
 * 不影响这个需求。所以判据只跟总开关走：总闸 ON = 需要，OFF = 不需要。
 * @return 1=需要能量帧；0=不需要
 */
static uint8_t uart_energy_is_needed(void)
{
    return (fc_effect.on_off_flag == DEVICE_ON) ? 1 : 0;
}

/**
 * @brief 把“是否需要能量”同步给主控（能量传输请求 0x06 01/00）
 *
 * 只在需求变化时发送，避免重复帧：
 *   需要 → EA 02 06 01 F3；不需要 → EA 02 06 00 F2。
 * 只由总开机/总关机路径（soft_turn_on_the_light / soft_turn_off_lights）调用；
 * 切情景、切静态、分闸、遥控开关都不能动 0x06，否则段1 会超时清黑。
 */
void uart_energy_sync(void)
{
    static uint8_t uart_energy_is_on = 0; // 上次已发给主控的 0x06 状态
    uint8_t is_needed = uart_energy_is_needed();

    if (is_needed == uart_energy_is_on)
        return;

    uart_energy_is_on = is_needed;
    fb_rf433_music_on_off(is_needed ? UART_ENERGY_REQUEST_ON
                                    : UART_ENERGY_REQUEST_OFF);
}

/**
 * @brief 上报当前白光级数（灯控上报 0x05 0x17）
 * @param level 白光级数，有效范围 1~WHITE_LIGHT_MAX_LEVEL；本函数按传入值原样发送
 * @note 帧总长 6 字节；本函数不夹紧 level，调用方负责传入有效级数。
 */
void uart_update_current_white_light_level(uint8_t level)
{
    uint8_t fb_433_buf[6];
    fb_433_buf[0] = UART_FRAME_HEAD;          // 帧头
    fb_433_buf[1] = 0x03;                     // LEN：1 字节 CMD + 1 字节子命令 + 1 字节级数
    fb_433_buf[2] = UART_CMD_LED_CONTROL;     // 灯控命令（0x05）
    fb_433_buf[3] = UART_LED_RESP_WHITE_LEVEL; // 白光级数状态（0x05 0x17）
    fb_433_buf[4] = level; // 白光级数，范围 1~WHITE_LIGHT_MAX_LEVEL
    fb_433_buf[5] = creat_crc(fb_433_buf, 6); // CRC

    uart_a_send_api(fb_433_buf, 6);
}

/**
 * @brief 上报当前白光开关状态（灯控上报 0x05 0x16）
 * @param power 白光开关状态：0=关，1=开；按传入值原样发送
 * @note 帧总长 6 字节。
 */
void uart_update_current_white_light_power(uint8_t power)
{
    uint8_t fb_433_buf[6];
    fb_433_buf[0] = UART_FRAME_HEAD;          // 帧头
    fb_433_buf[1] = 0x03;                     // LEN：1 字节 CMD + 1 字节子命令 + 1 字节开关
    fb_433_buf[2] = UART_CMD_LED_CONTROL;     // 灯控命令（0x05）
    fb_433_buf[3] = UART_LED_RESP_WHITE_POWER; // 白光开关状态（0x05 0x16）
    fb_433_buf[4] = power;                    // 0=关，1=开
    fb_433_buf[5] = creat_crc(fb_433_buf, 6); // CRC

    uart_a_send_api(fb_433_buf, 6);
}

/* ============================================================================
 * 应用层命令映射与处理 (开发调试用)
 * ============================================================================ */

#if 0
/*
 * 历史映射代码（未参与编译，不要当协议定义用）：
 * 这里的 0x09 / 0x0E 等含义已随 MT2110 调整，当前命令码见 uart_cmd.h
 * 与 docs/reference/串口协议.md；下面的合成帧 LEN=0、无 CRC，也不符合当前校验。
 *
功能说明                串口指令
灯光恢复默认            EA,00,05,00
幻彩开灯                EA,00,05,01
幻彩关灯                EA,00,05,02
幻彩开关灯切换	        EA,00,05,03
RGB开灯	                EA,00,05,04
RGB关灯	                EA,00,05,05
RGB开关灯切换	        EA,00,05,06
幻彩样式切换	        EA,00,05,01	EA,00,05,07
速度（单键版）	        EA,00,05,08
RGB样式切换	            EA,00,05,04	EA,00,05,09
幻彩静态亮度（单键版）	EA,00,05,0E	EA,00,05,0A
RGB静态亮度（单键版）	EA,00,05,0D	EA,00,05,0A
幻彩静态色切换	        EA,00,05,0E	EA,00,05,10
关闭全部灯	            EA,00,05,0B
打开全部灯	            EA,00,05,0C
进入遥控器配对模式	    EA,00,05,11
*/

/**
 * @brief 应用层命令枚举定义
 * @note 用于调试和开发阶段的命令映射
 */
enum {
    AWS_APP_CMD_START = 0,
    AWS_APP_CMD_RESUME_STYLE,           // 恢复默认样式
    AWS_APP_CMD_WS2812_POWER_ON,        // WS2812开灯
    AWS_APP_CMD_WS2812_POWER_OFF,       // WS2812关灯
    AWS_APP_CMD_WS2812_POWER_SW,        // WS2812开关切换
    AWS_APP_CMD_RGB_POWER_ON,           // RGB开灯
    AWS_APP_CMD_RGB_POWER_OFF,          // RGB关灯
    AWS_APP_CMD_RGB_POWER_SW,           // RGB开关切换
    AWS_APP_CMD_WS2812_STYLE_NEXT,      // WS2812样式切换
    AWS_APP_CMD_WS2812_SPEED_SLOWER,    // WS2812速度减慢
    AWS_APP_CMD_WS2812_SPEED_FASTER,    // WS2812速度加快
    AWS_APP_CMD_RGB_STYLE_NEXT,         // RGB样式切换
    AWS_APP_CMD_WS2812_BRIGHTNESS_UP,   // WS2812亮度增加
    AWS_APP_CMD_WS2812_BRIGHTNESS_DOWN, // WS2812亮度降低
    AWS_APP_CMD_RGB_BRIGHTNESS_UP,      // RGB亮度增加
    AWS_APP_CMD_RGB_BRIGHTNESS_DOWN,    // RGB亮度降低
    AWS_APP_CMD_WS2812_STATIC_NEXT,     // WS2812静态色切换
    AWS_APP_CMD_POWER_OFF,              // 全部关灯
    AWS_APP_CMD_POWER_ON,               // 全部开灯
    AWS_APP_CMD_RF433_ENTER_PAIR,       // 进入RF433配对模式
};

/**
 * @brief 应用层命令重映射处理函数
 * @param index 命令索引
 * @note 将应用层命令映射为标准UART协议命令
 */
void uart_cmd_remap(u8 index)
{
    USER_DEBUG_PRINTF("%s\n", __func__);

    switch (index)
    {
    case AWS_APP_CMD_RESUME_STYLE:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x00 }, 4);
        break;
    case AWS_APP_CMD_WS2812_POWER_ON:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x01 }, 4);
        break;
    case AWS_APP_CMD_WS2812_POWER_OFF:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x02 }, 4);
        break;
    case AWS_APP_CMD_WS2812_POWER_SW:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x03 }, 4);
        break;
    case AWS_APP_CMD_RGB_POWER_ON:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x04 }, 4);
        break;
    case AWS_APP_CMD_RGB_POWER_OFF:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x05 }, 4);
        break;
    case AWS_APP_CMD_RGB_POWER_SW:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x06 }, 4);
        break;
    case AWS_APP_CMD_WS2812_STYLE_NEXT:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x01 }, 4); uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x07 }, 4);
        break;
        // case AWS_APP_CMD_WS2812_SPEED:
        //     uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x08 }, 4);
        //     break;
    case AWS_APP_CMD_WS2812_SPEED_SLOWER:
        extern void speed_slow(void);
        speed_slow();
        break;
    case AWS_APP_CMD_WS2812_SPEED_FASTER:
        extern void speed_fast(void);
        speed_fast();
        break;
    case AWS_APP_CMD_RGB_STYLE_NEXT:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x04 }, 4); uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x09 }, 4);
        break;
        // case AWS_APP_CMD_WS2812_BRIGHTNESS:
        //     uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0E }, 4); uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0A }, 4);
        //     break;
    case AWS_APP_CMD_WS2812_BRIGHTNESS_UP:
        extern void rf433_pixel_color_bright_up(void);
        rf433_pixel_color_bright_up();
        break;
    case AWS_APP_CMD_WS2812_BRIGHTNESS_DOWN:
        extern void rf433_pixel_color_bright_down(void);
        rf433_pixel_color_bright_down();
        break;
        // case AWS_APP_CMD_RGB_BRIGHTNESS:
        //     uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0D }, 4); uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0A }, 4);
        //     break;
    case AWS_APP_CMD_RGB_BRIGHTNESS_UP:
        extern void rf433_rgbw_color_bright_up(void);
        rf433_rgbw_color_bright_up();
        break;
    case AWS_APP_CMD_RGB_BRIGHTNESS_DOWN:
        extern void rf433_rgbw_color_bright_down(void);
        rf433_rgbw_color_bright_down();
        break;
    case AWS_APP_CMD_WS2812_STATIC_NEXT:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0E }, 4); uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x10 }, 4);
        break;
    case AWS_APP_CMD_POWER_OFF:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0B }, 4);
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x02 }, 4);  // 因为AWS_APP_CMD_POWER_OFF这个对应的指令存在有时不能彻底关闭幻彩，所以加多个指令辅助关闭幻彩
        break;
    case AWS_APP_CMD_POWER_ON:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x0C }, 4);
        break;
    case AWS_APP_CMD_RF433_ENTER_PAIR:
        uart_key_handle((u8[]) { 0xEA, 0x00, 0x05, 0x11 }, 4);
        break;
    }
}

void uart_cmd_event(u8 *buffer, int len)
{
    switch (buffer[0])
    {
    case 0x01:  // 灯开关
        if (buffer[1] == 0x01)
        {   // 幻彩开关
            if (buffer[2] == 0)
                uart_cmd_remap(AWS_APP_CMD_WS2812_POWER_OFF);
            else if (buffer[2] == 1)
                uart_cmd_remap(AWS_APP_CMD_WS2812_POWER_ON);
            else if (buffer[2] == 2)
                uart_cmd_remap(AWS_APP_CMD_WS2812_POWER_SW);
        }
        else if (buffer[1] == 0x02)
        {   // RGB开关
            if (buffer[2] == 0)
                uart_cmd_remap(AWS_APP_CMD_RGB_POWER_OFF);
            else if (buffer[2] == 1)
                uart_cmd_remap(AWS_APP_CMD_RGB_POWER_ON);
            else if (buffer[2] == 2)
                uart_cmd_remap(AWS_APP_CMD_RGB_POWER_SW);
        }
        else if (buffer[1] == 0x03)
        {   // 总开关
            if (buffer[2] == 0)
                uart_cmd_remap(AWS_APP_CMD_POWER_OFF);
            else if (buffer[2] == 1)
                uart_cmd_remap(AWS_APP_CMD_POWER_ON);
            else if (buffer[2] == 3)
                uart_cmd_remap(AWS_APP_CMD_RESUME_STYLE);  // 灯光恢复默认样式
        }
        break;

    case 0x02:  // 幻彩相关控制
        if (buffer[1] == 0x01)
        {   // 样式切换
            if (buffer[2] == 0x01)
            {   // 动态样式
                uart_cmd_remap(AWS_APP_CMD_WS2812_STYLE_NEXT);
            }
            else if (buffer[2] == 0x03)
            {   // 静态样式
                uart_cmd_remap(AWS_APP_CMD_WS2812_STATIC_NEXT);
            }
        }
        else if (buffer[1] == 0x02)
        {   // 速度
            if (buffer[2] == 0x01)
                uart_cmd_remap(AWS_APP_CMD_WS2812_SPEED_FASTER);
            else if (buffer[2] == 0x02)
                uart_cmd_remap(AWS_APP_CMD_WS2812_SPEED_SLOWER);
        }
        else if (buffer[1] == 0x03)
        {   // 静态亮度
            if (buffer[2] == 0x01)
                uart_cmd_remap(AWS_APP_CMD_WS2812_BRIGHTNESS_UP);
            else if (buffer[2] == 0x02)
                uart_cmd_remap(AWS_APP_CMD_WS2812_BRIGHTNESS_DOWN);
        }
        break;

    case 0x03:  // RGB相关控制
        if (buffer[1] == 0x01)
        {   // 样式切换
            if (buffer[2] == 0x01)
                uart_cmd_remap(AWS_APP_CMD_RGB_STYLE_NEXT);
        }
        else if (buffer[1] == 0x03)
        {   // 静态亮度
            if (buffer[2] == 0x01)
                uart_cmd_remap(AWS_APP_CMD_RGB_BRIGHTNESS_UP);
            else if (buffer[2] == 0x02)
                uart_cmd_remap(AWS_APP_CMD_RGB_BRIGHTNESS_DOWN);
        }
        break;

    case 0x04:
        if (buffer[1] == 0x01)
        {
            if (buffer[2] == 0x01)
            {   // 进入RF433配对状态
                uart_cmd_remap(AWS_APP_CMD_RF433_ENTER_PAIR);
            }
        }
        break;
    }
}
#endif
