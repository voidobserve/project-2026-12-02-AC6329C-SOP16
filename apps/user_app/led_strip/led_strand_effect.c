/**
 * @file    led_strand_effect.c
 * @brief   MT2110 灯效业务层：情景/音乐/静态、开关、段装配、开机动画
 * @depend  WS2812FX、ws2812fx_effect、uart_a（串口命令与上报）、save_flash
 *
 * 段1（LEDC0）默认跑七配色频谱（可用宏回退旧频谱），段2（LEDC1）跑 14 档情景/音乐；
 * 两段灯珠数分别由板级 USER_WS2812_SEGMENT_1_LEN/2_LEN 决定，本文件不写死颗数。
 * 主控命令与帧格式见 uart_a.c 和 docs/reference/串口协议.md。
 */
#include "system/includes.h"
#include "led_strand_effect.h"
#include "WS2812FX.H"
#include "ws2812fx_effect.h"
#include "user_config.h"
#include "uart_cmd.h"
#include "Adafruit_NeoPixel.H"
#include "tuya_ble_type.h"
#include "asm/mcpwm.h"
#include "ble_trans_profile.h"
#include "btstack/le/att.h"

// #define PC_SERIAL_DEBUG

extern void printf_buf(u8 *buf, u32 len);
static void static_mode(void);
static void ls_scene_effect(void);
void music_effect(void);
void fc_set_style_custom(void);
static void strand_rainbow(void);
void strand_breath(void);
void strand_twihkle(void);
void strand_flow_water(void);
void strand_chas_light(void);
void strand_colorful(void);
void mutil_seg_grandual(void);
void ls_set_colors(uint8_t n, color_t *c);
void ls_set_colors2(uint8_t n, color_t *c);
void soft_turn_off_lights(void);   //软关灯处理
void soft_turn_on_the_light(void); //软开灯处理

extern void uart_energy_sync(void);

fc_effect_t fc_effect; //幻彩灯串效果数据

//-------------------------------数组不能修改---------------------------//
// 和通信协议对应
u8 rgb_sequence_map[6] = {
    NEO_RGB, NEO_RBG, NEO_GRB, NEO_GBR, NEO_BRG, NEO_BGR,
};

#define MAX_STATIC_N 11
// 静态效果颜色map
const u32 fc_static_map[MAX_STATIC_N] = {
    RED,   //0
    GREEN, //1
    BLUE,  //2
    // WHITE,  //3
    0xEEEEEE, //3-MT4321降功率，将白色改低RGB值
    YELLOW,   //4
    CYAN,     //5
    MAGENTA,  //6
    PURPLE,   //7
    ORANGE,   //8
    PINK,     //9
    GRAY,     //10
};

//------------------------------------------------------------------------//

/* 物理灯数上限：段0(七彩) + 段1(幻彩1) + 段2(幻彩2)，由板级配置决定，编译期常量 */
#define FC_LED_NUM_MAX                                                         \
    (USER_WS2812_SEGMENT_0_LEN + USER_WS2812_SEGMENT_1_LEN +                   \
     USER_WS2812_SEGMENT_2_LEN)

// 效果数据初始化
void fc_data_init(void)
{

    fc_effect.on_off_flag = DEVICE_OFF;      //总开关
    fc_effect.rgbw_on_off_flag = DEVICE_OFF; //七彩灯开关
    fc_effect.led_on_off_flag = DEVICE_OFF;  //幻彩灯开关
    fc_effect.led1_on_off_flag = DEVICE_OFF; //幻彩灯开关

    fc_effect.last_rgbw_on_off_flag = DEVICE_ON;
    fc_effect.last_led_on_off_flag = DEVICE_ON;
    fc_effect.last_led1_on_off_flag = DEVICE_ON;

    fc_effect.led_num_max = FC_LED_NUM_MAX; //段0+幻彩1+幻彩2
    fc_effect.led_num = FC_LED_NUM_MAX;     //段0+幻彩1+幻彩2

    fc_effect.Now_state = IS_light_music;
    fc_effect.custom_index = 10;
    fc_effect.rgbw.r = 0;
    fc_effect.rgbw.g = 0;
    fc_effect.rgbw.b = 0;

    fc_effect.dream_scene.speed = 100;
    fc_effect.sequence = NEO_GRB; //幻彩这个初始才，R是255时，才亮红光
    fc_effect.b = USER_BRIGHTNESS_MAX;
    fc_effect.static_mode_brightness = 8;
    fc_effect.speed = 80;
    fc_effect.music.m = 8;
    fc_effect.music.s = 100; //灵敏度

    fc_effect.color_i = 12;
    fc_effect.huancai_color_i = 0;
    fc_effect.rgbw_i = 0;

#if WHITE_LIGHT_EX_ENABLE
    fc_effect.ex_white_light_power = 0;
    fc_effect.ex_white_light_level = WHITE_LIGHT_MAX_LEVEL;
#endif
}

/*
 * 上电固定灯点数：灯带长度由板级配置的物理灯数决定，不跟随VM里保存的值。
 *
 * 无线升级会保留VM区（lib_update_config.c: support_vm_data_keep = 1），
 * VM 里的 led_num/led_num_max 是旧固件写的：旧固件的段长/总灯数可能与当前板级配置
 * FC_LED_NUM_MAX 不同；升级后若仍按旧值初始化，WS2812FX/NeoPixel 的 numLEDs 就会比当前配置小，
 * 末尾灯珠的写操作被库直接丢弃（现象：最长那路最后几颗不亮，USB 整片下载后正常）。
 */
void fc_led_num_fix(void)
{
    fc_effect.led_num_max = FC_LED_NUM_MAX;
    fc_effect.led_num = FC_LED_NUM_MAX;
}

#ifdef PC_SERIAL_DEBUG
void pc_serial_debug_next_ws2812_mode(void *priv)
{
    /* 调试合成帧：CRC 写成 0xFF（不合规），uart_key_handle() 不校验 CRC 才能走到；
       正常协议帧不要照抄。 */
    uart_key_handle((uint8_t[]){UART_FRAME_HEAD, 0x02, UART_CMD_LED_CONTROL,
                                UART_LED_SUBCMD_LONG_MODE_NEXT, 0xFF},
                    5);

    sys_timeout_add(NULL, pc_serial_debug_next_ws2812_mode, 5000);
}
void pc_serial_debug_switch_ws2812_power(void *priv)
{
    static uint8_t power = 0;

    power ^= 1;
    if (power == 1) {
        soft_turn_on_the_light();
    } else {
        soft_turn_off_lights();
    }
}
void pc_serial_debug_poweron(void *priv)
{
    // soft_turn_on_the_light();
    // uart_key_handle((uint8_t[]) { UART_FRAME_HEAD, 0x02, UART_CMD_LED_CONTROL,
    //                               UART_LED_SUBCMD_LONG_MODE_NEXT, 0xFF }, 5);
    // uart_key_handle((uint8_t[]) { UART_FRAME_HEAD, 0x02, UART_CMD_LED_CONTROL,
    //                               UART_LED_SUBCMD_LONG_MODE_NEXT, 0xFF }, 5);

    // sys_timeout_add(NULL, pc_serial_debug_next_ws2812_mode, 5000);

    sys_timeout_add(NULL, pc_serial_debug_switch_ws2812_power, 5000);
}
#endif

//上电初始化
void full_color_init(void)
{

    // 默认上电将七彩灯灭，等待音响来决定亮颜色
    fc_effect.rgbw.r = 0;
    fc_effect.rgbw.g = 0;
    fc_effect.rgbw.b = 0;
    WS2812FX_init(fc_effect.led_num, fc_effect.sequence);
    WS2812FX_setBrightness(fc_effect.b);

    // if (fc_effect.on_off_flag == DEVICE_ON)
    // {
    //     soft_turn_on_the_light();
    // }
    // else
    fc_effect.on_off_flag = DEVICE_OFF;
    {
        soft_turn_off_lights();
    }

#ifdef PC_SERIAL_DEBUG
    sys_timeout_add(NULL, pc_serial_debug_poweron, 1000);
#endif
}

/**
 * @brief 向app反馈灯开关状态
 *
 */
/* 旧 BLE FFF1 状态反馈接口：当前无调用，保留备用 */
#if 0
void fb_led_on_off_state(void)
{
    uint8_t Send_buffer[6];
    Send_buffer[0] = 0x01;
    Send_buffer[1] = 0x01;
    Send_buffer[2] = fc_effect.on_off_flag; //
    extern void zd_fb_2_app(u8 * p, u8 len);
    zd_fb_2_app(Send_buffer, 3);
}
#endif

/**************************************************软件开机*****************************************************/
// u8 ledreset_f = 0;

void soft_turn_on_the_light(void) //软开灯处理
{
    USER_DEBUG_PRINTF("%s %d\n", __FUNCTION__, __LINE__);

    fc_effect.on_off_flag = DEVICE_ON;
    // fc_effect.rgbw_on_off_flag = DEVICE_ON;
    // fc_effect.led_on_off_flag = DEVICE_ON; //幻彩灯开关
    // fc_effect.led1_on_off_flag = DEVICE_ON; //幻彩灯开关

    // 恢复主机关机前记录的状态
    USER_DEBUG_PRINTF("rgbw on_off: %d -> %d\n", fc_effect.rgbw_on_off_flag,
                      fc_effect.last_rgbw_on_off_flag);
    USER_DEBUG_PRINTF("led  on_off: %d -> %d\n", fc_effect.led_on_off_flag,
                      fc_effect.last_led_on_off_flag);
    USER_DEBUG_PRINTF("led1 on_off: %d -> %d\n", fc_effect.led1_on_off_flag,
                      fc_effect.last_led1_on_off_flag);
    fc_effect.rgbw_on_off_flag = fc_effect.last_rgbw_on_off_flag;
    fc_effect.led_on_off_flag = fc_effect.last_led_on_off_flag;
    fc_effect.led1_on_off_flag = fc_effect.last_led1_on_off_flag;

    WS2812FX_start();

    // ledreset_f = 2;  // 在aws_rgb_mode_update()内会先跑开机灯光效果，完成后会自动调用当前的幻彩灯效果
    aws_rgb_mode_update(2); // 更新灯光+跑开机灯光效果

    USER_DEBUG_PRINTF("soft_turn_on_the_light\n");

    /* 能量传输请求（0x06）只跟总开关走：总开机 → 06 01。
       段1 在整机开机期间全程要能量帧，切情景/静态时不能再发 06 00。 */
    uart_energy_sync();

    uart_update_current_white_light_power(user_ex_white_light_get_power());
    uart_update_current_white_light_level(
        user_ex_white_light_get_level()); // 开机同步白灯亮度
}

ON_OFF_FLAG get_on_off_state(void)
{
    return fc_effect.on_off_flag;
}

void set_on_off_led(u8 on_off)
{
    fc_effect.on_off_flag = on_off;

    if (fc_effect.on_off_flag == DEVICE_ON) {
        soft_turn_on_the_light();
    } else {
        soft_turn_off_lights();
    }
}

/***************************************************软件关机*****************************************************/
void soft_turn_off_lights(void) // 软关灯处理
{
    USER_DEBUG_PRINTF("%s %d\n", __FUNCTION__, __LINE__);

    if (fc_effect.on_off_flag == DEVICE_ON) { // 记录主机关机前状态
        fc_effect.last_rgbw_on_off_flag = fc_effect.rgbw_on_off_flag;
        fc_effect.last_led_on_off_flag = fc_effect.led_on_off_flag;
        fc_effect.last_led1_on_off_flag = fc_effect.led1_on_off_flag;
    }

    fc_effect.on_off_flag = DEVICE_OFF;
    fc_effect.rgbw_on_off_flag = DEVICE_OFF;
    fc_effect.led_on_off_flag = DEVICE_OFF;  //幻彩灯开关
    fc_effect.led1_on_off_flag = DEVICE_OFF; //幻彩灯开关
    /* 总关机 → 关闭能量传输（0x06 00）；中间切模式/分闸不会走到这里 */
    uart_energy_sync();

    USER_DEBUG_PRINTF("rgbw on_off: %d -> %d\n",
                      fc_effect.last_rgbw_on_off_flag,
                      fc_effect.rgbw_on_off_flag);
    USER_DEBUG_PRINTF("led  on_off: %d -> %d\n", fc_effect.last_led_on_off_flag,
                      fc_effect.led_on_off_flag);
    USER_DEBUG_PRINTF("led1 on_off: %d -> %d\n",
                      fc_effect.last_led1_on_off_flag,
                      fc_effect.led1_on_off_flag);

    WS2812FX_stop();
    USER_DEBUG_PRINTF("soft_turn_off_light!!\n");
}

/*************************************************** 常规的七彩灯具效果 *****************************************************/
/*静态，跳变，渐变，呼吸，频闪*/
//-----------------------------------------------------------------------------------------静态效果
// app指令，模式中的静态效果
void fc_static_effect(u8 n)
{
    fc_effect.Now_state = IS_STATIC;

    fc_effect.dream_scene.rgb[0].r = (fc_static_map[n] >> 16) & 0xff;
    fc_effect.dream_scene.rgb[0].g = (fc_static_map[n] >> 8) & 0xff;
    fc_effect.dream_scene.rgb[0].b = (fc_static_map[n]) & 0xff;

    set_fc_effect();
}
//app指令，色盘的颜色指令
void set_static_mode(u8 r, u8 g, u8 b)
{
    fc_effect.Now_state = IS_STATIC;
    fc_effect.dream_scene.rgb[0].r = r;
    fc_effect.dream_scene.rgb[0].g = g;
    fc_effect.dream_scene.rgb[0].b = b;

    set_fc_effect();
}

#define USER_SEGMENT_COUNT 3
typedef enum
{
#if USER_WS2812_SEGMENT_0_LEN
    USER_SEGMENT0_INDEX = 0,
#endif
#if USER_WS2812_SEGMENT_1_LEN
    USER_SEGMENT1_INDEX,
#endif
#if USER_WS2812_SEGMENT_2_LEN
    USER_SEGMENT2_INDEX,
#endif
} user_segment_index_e;

#if USER_WS2812_SEGMENT_0_LEN
#define USER_SEGMENT0_START 0
#define USER_SEGMENT0_END (USER_SEGMENT0_START + USER_WS2812_SEGMENT_0_LEN - 1)
#endif

#if USER_WS2812_SEGMENT_1_LEN
#define USER_SEGMENT1_START (USER_SEGMENT0_START + USER_WS2812_SEGMENT_0_LEN)
#define USER_SEGMENT1_END (USER_SEGMENT1_START + USER_WS2812_SEGMENT_1_LEN - 1)
#endif

#if USER_WS2812_SEGMENT_2_LEN
#define USER_SEGMENT2_START (USER_SEGMENT1_START + USER_WS2812_SEGMENT_1_LEN)
#define USER_SEGMENT2_END (USER_SEGMENT2_START + USER_WS2812_SEGMENT_2_LEN - 1)
#endif

struct _user_led_segment_t
{
    uint16_t start;
    uint16_t end;
};
struct _user_led_segment_t user_led_segments[USER_SEGMENT_COUNT] = {
#if USER_WS2812_SEGMENT_0_LEN
    [USER_SEGMENT0_INDEX] = {USER_SEGMENT0_START, USER_SEGMENT0_END},
#endif
#if USER_WS2812_SEGMENT_1_LEN
    [USER_SEGMENT1_INDEX] = {USER_SEGMENT1_START, USER_SEGMENT1_END},
#endif
#if USER_WS2812_SEGMENT_2_LEN
    [USER_SEGMENT2_INDEX] = {USER_SEGMENT2_START, USER_SEGMENT2_END},
#endif
};

static void static_mode(void)
{
    // WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_static,                        //效果
        0,  //颜色，WS2812FX_setColors设置
        0,  //速度
        0); //选项，这里像素点大小：1

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &WS2812FX_mode_static,                        //效果
        0,  //颜色，WS2812FX_setColors设置
        0,  //速度
        0); //选项，这里像素点大小：1

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(1, &fc_effect.dream_scene.rgb[0]);
    ls_set_colors2(1, &fc_effect.dream_scene.rgb[0]);
    if (fc_effect.b > USER_BRIGHTNESS_MAX)
        fc_effect.b = USER_BRIGHTNESS_MAX;
    WS2812FX_setBrightness(fc_effect.b);
    WS2812FX_start();
    WS2812FX_trigger();
}

//-----------------------------------------------------------------------------------------跳变效果

//开机跳变效果
void led_poweron_play(void)
{
    uint32_t scene_colors[3];
    color_t scene_c[3];
    uint8_t i;
    scene_c[0].r = (RED >> 16) & 0xff;
    scene_c[0].g = (RED >> 8) & 0xff;
    scene_c[0].b = (RED >> 0) & 0xff;
    scene_c[1].r = (GREEN >> 16) & 0xff;
    scene_c[1].g = (GREEN >> 8) & 0xff;
    scene_c[1].b = (GREEN >> 0) & 0xff;
    scene_c[2].r = (BLUE >> 16) & 0xff;
    scene_c[2].g = (BLUE >> 8) & 0xff;
    scene_c[2].b = (BLUE >> 0) & 0xff;
    fc_effect.dream_scene.c_n = 3;
    extern uint16_t led_poweron_jump(void);
    extern uint16_t led_poweron_jump2(void);
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &led_poweron_jump,                            //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &led_poweron_jump2,                           //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);

    for (i = 0; i < 3; i++) {
        scene_colors[i] = scene_c[i].r << 16 | scene_c[i].g << 8 | scene_c[i].b;
    }

    WS2812FX_setColors(1, scene_colors);
    WS2812FX_setColors(2, scene_colors);

    WS2812FX_start();
    WS2812FX_trigger();
}

//跳变，固定速度 2 秒跳一次
void led_scene_jump(void)
{
    extern uint16_t led_scene_multi_color_jump(void);
    // WS2812FX_stop(); //不能加，加了会灭全部幻彩灯，客户不想要
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &led_scene_multi_color_jump,                  //效果
        0,    //颜色，WS2812FX_setColors设置
        2000, //速度
        0);   //选项，这里像素点大小：3

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &led_scene_multi_color_jump,                  //效果
        0,    //颜色，WS2812FX_setColors设置
        2000, //速度
        0);   //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);

    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    WS2812FX_start();
    WS2812FX_trigger();
}

//-----------------------------------------------------------------------------------------渐变效果
// 多段，不同颜色渐变
void mutil_seg_grandual(void)
{
    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_mutil_fade,                    //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

void led_scene_multi_color_gradual(void)
{

    extern uint16_t WS2812FX_mutil_c_gradual(void);
    extern uint16_t WS2812FX_mutil_c_gradual2(void);

    WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mutil_c_gradual,                    //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3,反向/反向

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &WS2812FX_mutil_c_gradual2,                   //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    WS2812FX_start();
    WS2812FX_trigger();
}

//-----------------------------------------------------------------------------------------呼吸效果
//标准呼吸
void strand_breath(void)
{
    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_mutil_breath,                  //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//单色呼吸
void single_c_breath(void)
{
    extern uint16_t WS2812FX_mode_breath(void);
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_breath,                        //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//七个色循环，单色呼吸
void mutil_c_breath(void)
{
    extern uint16_t WS2812FX_mutil_breath(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mutil_breath,                       //效果
        0,                                //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed / 10, //速度
        SIZE_MEDIUM);
    //选项，这里像素点大小：3
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &WS2812FX_mutil_breath,                       //效果
        0,                                //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed / 10, //速度
        SIZE_MEDIUM);                     //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//-----------------------------------------------------------------------------------------频闪效果
void ls_strobe(void)
{
    extern uint16_t WS2812FX_mutil_strobe(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mutil_strobe,                       //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);
    //选项，这里像素点大小：3
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &WS2812FX_mutil_strobe,                       //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

/*************************************************** 常规的幻彩灯具效果 *****************************************************/
/*流水，过渡，跑动，开幕，闭幕，流星，流星雨，星空*/

//-----------------------------------------------------------------------------------------流水效果
void strand_flow_water(void)
{
    uint8_t option;
    // 正向
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = SIZE_MEDIUM | 0;
    } else {
        option = SIZE_MEDIUM | REVERSE;
    }

    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_multi_block_scan,              //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3,反向/反向
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

// 两种颜色混合流水效果，渐变色流水
void tow_color_fix_flow(void)
{
    extern uint16_t WS2812FX_mode_running_lights(void);

    uint8_t option;
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = 0;
    } else {
        option = REVERSE;
    }
    // WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_running_lights,                //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：1
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//-----------------------------------------------------------------------------------------彩虹效果
static void strand_rainbow(void)
{

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_mutil_fade,                    //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_SMALL);                 //选项，这里像素点大小：1

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

void rainbow_flow(void)
{

    extern uint16_t WS2812FX_mode_rainbow_cycle(void);
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_rainbow_cycle,                 //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：1

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//-----------------------------------------------------------------------------------------闪烁效果
void strand_twihkle(void)
{
    uint8_t option;
    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_mutil_twihkle,                 //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_SMALL);                 //选项，这里像素点大小：1
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//------------------------------------------------------------------------------------------追光效果
void strand_chas_light(void)
{

    // 正向
    if (fc_effect.dream_scene.direction == IS_forward) {
        WS2812FX_setSegment_colorOptions(
            USER_SEGMENT1_INDEX,                          // 第N段
            user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
            user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
            &WS2812FX_mode_multi_forward_same,            //效果
            0,                           //颜色，WS2812FX_setColors设置
            fc_effect.dream_scene.speed, //速度
            0);                          //选项
    } else {
        WS2812FX_setSegment_colorOptions(
            USER_SEGMENT1_INDEX,                          // 第N段
            user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
            user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
            &WS2812FX_mode_multi_back_same,               //效果
            0,                           //颜色，WS2812FX_setColors设置
            fc_effect.dream_scene.speed, //速度
            0);
    }
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//------------------------------------------------------------------------------------------炫彩效果
void strand_colorful(void)
{
    uint8_t option;
    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_multi_block_scan,              //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_SMALL);                 //选项，这里像素点大小：1
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//------------------------------------------------------------------------------------------星空效果
// 单点单色随机闪现
void single_c_flash_random(void)
{
    extern uint16_t WS2812FX_mode_fire_flicker_intense(void);
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_fire_flicker_intense,          //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    WS2812FX_start();
    WS2812FX_trigger();
}

// 从的颜色池抽取颜色闪现，以段为单位，闪现位置随机
void seg_mutil_c_flash_random(void)
{
    extern uint16_t WS2812FX_mode_fireworks(void);
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_fireworks,                     //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//------------------------------------------------------------------------------------------流星效果
void single_c_meteor(void)
{
    extern uint16_t meteor_signle_c(void);
    extern uint16_t meteor_signle_c2(void);
    uint8_t option;
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = 0 | FADE_XSLOW;
    } else {
        option = REVERSE | FADE_XSLOW;
    }

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &meteor_signle_c,                             //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &meteor_signle_c2,                            //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
// 带有背景色的流星，每次只有一个流星，流星时间间隔3秒
void background_meteor(void)
{
    extern uint16_t meteor_bc(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &meteor_bc,                                   //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//单个，全彩颜色的流星效果
void color_meteor(void)
{

    extern uint16_t single_color_meteor(void);
    uint8_t option;
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = 0 | SIZE_XLARGE;
    } else {
        option = REVERSE | SIZE_XLARGE;
    }

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &single_color_meteor,                         //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//跳变的流星效果
void color_jump_meteor(void)
{

    extern uint16_t jump_meteor(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &jump_meteor,                                 //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//渐变的流星效果
void color_gradual_meteor(void)
{
    extern uint16_t gradual_meteor(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &gradual_meteor,                              //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        SIZE_MEDIUM);                //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//------------------------------------------------------------------------------------------开幕效果
void open_mode(void)
{
    extern uint16_t open_effect(void);
    extern uint16_t fu_open_effect(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &open_effect,                                 //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &fu_open_effect,                              //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//------------------------------------------------------------------------------------------闭幕效果
void close_mode(void)
{
    extern uint16_t close_effect(void);

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &close_effect,                                //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &close_effect,                                //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}
//------------------------------------------------------------------------------------------跑动效果
//多颜色跑动效果
void dot_running(void)
{
    uint8_t option;
    extern uint16_t led_scene_dot_running1(void);
    extern uint16_t led_scene_dot_running2(void);

    // 正向
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = SIZE_MEDIUM | 0;
    } else {
        option = SIZE_MEDIUM | REVERSE;
    }

    WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &led_scene_dot_running1,                      //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3,反向/反向

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &led_scene_dot_running2,                      //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        option);                     //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

//反弹流水
void rebound_flow(void)
{

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &WS2812FX_mode_larson_scanner, 0, fc_effect.dream_scene.speed,
        FADE_SLOW);

    WS2812FX_start();
    WS2812FX_trigger();
}
/*多色叠加*/
void superposition_mutil_effect(void)
{

    uint8_t option;
    extern uint16_t multi_superposition(void);

    // 正向
    if (fc_effect.dream_scene.direction == IS_forward) {
        option = 0;
    } else {
        option = REVERSE;
    }

    //WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &multi_superposition,                         //效果
        0,                             //颜色，WS2812FX_setColors设置
        (fc_effect.dream_scene.speed), //速度
        option);                       //选项，这里像素点大小：3,反向/反向
    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

/*************************************************** 其他效果 *****************************************************/
// ---------------------------------------------------------------------------------------------------------涂抹效果

/************************************************** API *****************************************************/

// ---------------------------------------------------------------------------------------------------------音乐效果

//-------------------------------------------------speed
u16 get_max_sp(void)
{
    u16 s;
    s = fc_effect.led_num * 30 / 1000;
    if (s < 10)
        s = 10;
    return s; //每个LED30us
}

// 最慢500ms一帧,s:1-100%
void ls_set_speed(uint8_t s)
{

    fc_effect.dream_scene.speed = 500 - (500 * s / 100);
    if (fc_effect.dream_scene.speed < 10) {
        fc_effect.dream_scene.speed = 10;
    }

    set_fc_effect();
}

/* 调速度/亮度等“只改参数”的路径：按当前状态重挂对应效果，不能一律按情景重装 */
static void effect_refresh(void)
{
    switch (fc_effect.Now_state) {
    case IS_light_scene:
        ls_scene_effect();
        break;
    case IS_light_music:
        music_effect();
        break;
    case IS_STATIC:
        static_mode();
        break;
    default:
        break;
    }
    /* 2110：段1 始终是频谱，参数变更后补挂 */
    mid_spectrum_attach();
}

void speed_fast(void)
{
    if (fc_effect.dream_scene.speed > 100) {
        fc_effect.dream_scene.speed -= 100;
    } else {
        fc_effect.dream_scene.speed = 50;
    }
    USER_DEBUG_PRINTF("fc_effect.dream_scene.speed  = %d",
                      fc_effect.dream_scene.speed);
    effect_refresh();
}

void speed_slow(void)
{
    if (fc_effect.dream_scene.speed < 500 - 100) {
        fc_effect.dream_scene.speed += 100;
    } else {
        fc_effect.dream_scene.speed = 500;
    }
    USER_DEBUG_PRINTF("fc_effect.dream_scene.speed  = %d",
                      fc_effect.dream_scene.speed);
    effect_refresh();
}

// ------------------------------------------------亮度
// 0-100
void set_bright(u8 b)
{
    if (b == 0)
        b = 10;
    fc_effect.b = 255 * b / 100;
    if (fc_effect.b > USER_BRIGHTNESS_MAX)
        fc_effect.b = USER_BRIGHTNESS_MAX;

    WS2812FX_setBrightness(fc_effect.b);
}

void bright_plus(void)
{
    if (fc_effect.static_mode_brightness < 8)
        fc_effect.static_mode_brightness++;
    // WS2812FX_show();
    WS2812FX_trigger();

    save_user_data_area3();
    USER_DEBUG_PRINTF("\n fc_effect.b = %d", fc_effect.b);
}

void bright_sub(void)
{
    if (fc_effect.static_mode_brightness > 1)
        fc_effect.static_mode_brightness--;
    // WS2812FX_show();
    WS2812FX_trigger();

    save_user_data_area3();
    USER_DEBUG_PRINTF("\n fc_effect.b = %d", fc_effect.b);
}

/* *********************************样式 */
// 自定义样式
void fc_set_style_custom(void)
{
    fc_effect.Now_state = ACT_CUSTOM;
}

// ------------------------------------------------RGB顺序
// s:0-5
void set_rgb_sequence(u8 s)
{
    if (s < 6) {
        fc_effect.sequence = rgb_sequence_map[s];
        //WS2812FX_stop();
        WS2812FX_init(fc_effect.led_num, fc_effect.sequence);
        fc_effect.custom_index = 2; //调整RGB顺序效果
        fc_set_style_custom();      //自定义效果
        set_fc_effect();
    }
}

// 设置各段颜色
// n颜色数量
// c颜色池指针
void ls_set_colors(uint8_t n, color_t *c)
{
    uint32_t colors[MAX_NUM_COLORS];
    uint8_t i;
    for (i = 0; i < n; i++) {
        colors[i] = c[i].r << 16 | c[i].g << 8 | c[i].b;
    }
    WS2812FX_setColors(1, colors);
}
void ls_set_colors2(uint8_t n, color_t *c)
{
    uint32_t colors[MAX_NUM_COLORS];
    uint8_t i;
    for (i = 0; i < n; i++) {
        colors[i] = c[i].r << 16 | c[i].g << 8 | c[i].b;
    }
    WS2812FX_setColors(2, colors);
}
void ls_set_colors0(uint8_t n, color_t *c)
{
    uint32_t colors[MAX_NUM_COLORS];
    uint8_t i;
    for (i = 0; i < n; i++) {
        colors[i] = c[i].r << 16 | c[i].g << 8 | c[i].b;
    }
    WS2812FX_setColors(0, colors);
}

// 设置fc_effect.dream_scene.rgb的颜色池
// n:0-MAX_NUM_COLORS
// c:WS2812FX颜色系，R<<16,G<<8,B在低8位
void ls_set_color(uint8_t n, uint32_t c)
{
    if (n < MAX_NUM_COLORS) {
        fc_effect.dream_scene.rgb[n].r = (c >> 16) & 0xff;
        fc_effect.dream_scene.rgb[n].g = (c >> 8) & 0xff;
        fc_effect.dream_scene.rgb[n].b = c & 0xff;
    }
}

/* 备用接口：当前无调用（运行时修改灯带长度 / 音乐子模式步进），保留备用 */
#if 0
// ------------------------------------------------灯带长度
void set_ls_lenght(u16 l)
{
    if (l > 2048)
        l = 2048;
    if (l > fc_effect.led_num_max)
        l = fc_effect.led_num_max;
    fc_effect.led_num = l;
    WS2812FX_stop();
    WS2812FX_init(fc_effect.led_num, fc_effect.sequence);
    WS2812FX_start();
    set_fc_effect();
    WS2812FX_trigger();
}

/*-------------------------------------------声控----------------------------------------*/
void music_mode_plus(void)
{
    fc_effect.music.m++;
    fc_effect.music.m %= 12;
    fc_effect.Now_state = IS_light_music;
    set_fc_effect();
}

void music_mode_sub(void)
{
    if (fc_effect.music.m > 0)
        fc_effect.music.m--;
    else
        fc_effect.music.m = 11;
    fc_effect.Now_state = IS_light_music;
    set_fc_effect();
}
#endif

void set_music_mode(u8 m)
{
    fc_effect.music.m = m;
    fc_effect.Now_state = IS_light_music;
    set_fc_effect();
}

void set_music_sensitive(u8 s)
{
    fc_effect.music.s = s;
}

void set_music_type(u8 ty)
{
    fc_effect.music.m_type = ty;
}

//-------------------------------------------------------------------流星
// 时间递减
// sub:减数，ms
//放在了while循环，10ms减一次
// fc_effect.meteor_period = 8;//默认8秒  周期值
// fc_effect.period_cnt = fc_effect.meteor_period*1000;  //ms,运行时的计数器 8000ms
void meteor_period_sub(void)
{
    if (fc_effect.period_cnt > 10) {
        fc_effect.period_cnt -= 10;
    } else {
        fc_effect.period_cnt = 0; //计数器清零
        if (fc_effect.mode_cycle) //模式循环完成，更新
        {
            fc_effect.period_cnt = fc_effect.meteor_period * 1000;
            fc_effect.mode_cycle = 0;
        }
    }
}

//清空计时
//作用：使用数组实现流星效果的函数，在切换的流星效果时，立即切换
void clean_period_cnt(void)
{
    fc_effect.period_cnt = 0;
}
// 0:计时完成
// 1：计时中
u8 get_effect_p(void)
{
    if (fc_effect.period_cnt > 0)
        return 1;
    else
        return 0;
}

/* 旧 APP 命令码表 / 遥控颜色码表：当前无引用，作为旧协议参考保留 */
#if 0
//app指令
const u8 app_cmd_collections[12][30] = {
    //三色跳变  速度固定 2s跳一下
    {0x04, 0x02, 0x7}, //三色跳变

    //呼吸  7  //只有一个呼吸，整段 速度可调
    {0x04, 0x02, 0x0B},

    //渐变    //只有一个整段渐变  速度可调
    {0x04, 0x02, 0x0A},

    //流星雨  速度可调
    {0x38, 0x00, 0x00, 0x0A, 0x17, 0x00, 0x05, 0x03, 0xFF, 0x00, 0x00, 0x00,
     0xFF, 0x00, 0x00, 0x00, 0xFF}, //11  三色流星雨
    {0x38, 0x00, 0x00, 0x0A, 0x17, 0x00, 0x05, 0x06, 0xFF,
     0x00, 0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF,
     0x00, 0xFF, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00}, //12 七色流星雨

    //标准跑动  //需要一个  速度可调
    {0x38, 0x00, 0x00, 0x19, 0x1C, 0x00, 0x05, 0x07, 0xFF, 0x00,
     0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0xFF, 0xFF, 0x00, 0xFF,
     0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00}, //34 红绿蓝青紫白 跑动

    {0x04, 0x02, 0x15},
    {0x04, 0x02, 0x16},
    {0x04, 0x02, 0x17},
    {0x04, 0x02, 0x18},
    {0x04, 0x02, 0x19},
    {0x04, 0x02, 0x1a},
};

const u8 yaokong_ctrl[7][3] = {
    //基本模式 7 一般是七彩灯
    {0x04, 0x02, 0x0}, //红色   0
    {0x04, 0x02, 0x2}, //绿色   1
    {0x04, 0x02, 0x1}, //蓝色   2
    {0x04, 0x02, 0x3}, //青色   3
    {0x04, 0x02, 0x4}, //黄色   4
    {0x04, 0x02, 0x5}, //紫色   5
    {0x04, 0x02, 0x6}, //白色   6
};
#endif

// 幻彩灯静态模式切换
void aws_pixels_static_mode_change(u8 dir)
{
    u32 yaokong_color = BLACK;

    if (fc_effect.led_on_off_flag == DEVICE_OFF &&
        fc_effect.led1_on_off_flag == DEVICE_OFF)
        return;

    if (fc_effect.Now_state == IS_STATIC) {
        if (dir == CHANGE_DIR_FORWARD) {
            fc_effect.huancai_color_i++;
            fc_effect.huancai_color_i %= 12;
        } else if (dir == CHANGE_DIR_BACKWARD) {
            if (fc_effect.huancai_color_i > 0)
                fc_effect.huancai_color_i--;
            else
                fc_effect.huancai_color_i = 12 - 1;
        } else if (dir == CHANGE_DIR_STAND) {
            fc_effect.huancai_color_i %= 12;
        }
    } else {
        if (dir == CHANGE_DIR_STAND) {
            return;
        }
    }

    switch (fc_effect.huancai_color_i) {
    default:
        fc_effect.huancai_color_i = 0;
    case 0:
        yaokong_color = RED;
        break;
    case 1:
        yaokong_color = GREEN;
        break;
    case 2:
        yaokong_color = BLUE;
        break;
    case 3:
        yaokong_color = CYAN;
        break;
    case 4:
        yaokong_color = YELLOW;
        break;
    case 5:
        yaokong_color = PINK;
        break;
    case 6:
        // yaokong_color = WHITE;  // 全功率白色
        yaokong_color = 0xEEEEEE; // MT-4321降功率白色
        break;
    case 7:
        yaokong_color = 0xE324E6; //粉红
        break;
    case 8:
        yaokong_color = 0xFF6100; //橙色
        break;
    case 9:
        yaokong_color = 0xFBB00F; //蛋壳色
        break;
    case 10:
        yaokong_color = 0x0BFF1C; //青绿色
        break;
    case 11:
        yaokong_color = 0x17E6F3; //天蓝色
        break;
    }

    fc_effect.Now_state = IS_STATIC;

    fc_effect.dream_scene.rgb[0].r = (yaokong_color >> 16) & 0xff;
    fc_effect.dream_scene.rgb[0].g = (yaokong_color >> 8) & 0xff;
    fc_effect.dream_scene.rgb[0].b = (yaokong_color) & 0xff;

    set_fc_effect();
    USER_DEBUG_PRINTF("fc_effect.huancai_color_i = %d",
                      fc_effect.huancai_color_i);
}

// 设置fc_effect.rgbw_scene.rgb的颜色池
// n:0-MAX_NUM_COLORS
// c:WS2812FX颜色系，R<<16,G<<8,B在低8位

void rgbw_set_mutil_color(uint8_t n, uint32_t c)
{
    if (n < MAX_NUM_COLORS) {
        fc_effect.rgbw_scene.rgb[n].r = (c >> 16) & 0xff;
        fc_effect.rgbw_scene.rgb[n].g = (c >> 8) & 0xff;
        fc_effect.rgbw_scene.rgb[n].b = c & 0xff;
    }
}

#if 0
// RGBW的io按键指令解析i
static void rgbw_app_effect_collections(u8 key_v)
{
    if (key_v == 0)//红
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw_on_off_flag = DEVICE_ON;
        fc_effect.rgbw.r = 255;
        fc_effect.rgbw.g = 0;
        fc_effect.rgbw.b = 0;

        fc_effect.custom_index = 10;  //静态
    }
    else if (key_v == 1)//绿
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw.r = 0;
        fc_effect.rgbw.g = 255;
        fc_effect.rgbw.b = 0;

        fc_effect.custom_index = 10;
    }
    else if (key_v == 2)//蓝
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw.r = 0;
        fc_effect.rgbw.g = 0;
        fc_effect.rgbw.b = 255;

        fc_effect.custom_index = 10;
    }
    else if (key_v == 3)//黄
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw.r = 255;
        fc_effect.rgbw.g = 255;
        fc_effect.rgbw.b = 0;

        fc_effect.custom_index = 10;
    }
    else if (key_v == 4)//青
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw.r = 0;
        fc_effect.rgbw.g = 255;
        fc_effect.rgbw.b = 255;

        fc_effect.custom_index = 10;
    }
    else if (key_v == 5)//紫
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.rgbw.r = 255;
        fc_effect.rgbw.g = 0;
        fc_effect.rgbw.b = 255;

        fc_effect.custom_index = 10;
    }
    else if (key_v == 6)//白光最亮
    {
        fc_effect.rgbw.r = 255;
        fc_effect.rgbw.g = 255;
        fc_effect.rgbw.b = 255;

        fc_effect.b = USER_BRIGHTNESS_MAX;

        WS2812FX_setBrightness(fc_effect.b);
        fc_effect.custom_index = 10;
    }
    else if (key_v == 7)  //七色渐变
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        rgbw_set_mutil_color(0, RED);
        rgbw_set_mutil_color(1, GREEN);
        rgbw_set_mutil_color(2, BLUE);
        rgbw_set_mutil_color(3, YELLOW);
        rgbw_set_mutil_color(4, CYAN);
        rgbw_set_mutil_color(5, MAGENTA);
        rgbw_set_mutil_color(6, WHITE);

        fc_effect.rgbw_scene.c_n = 7;
        fc_effect.custom_index = 12;
    }
    else if (key_v == 8)  //三色跳变
    {
        fc_effect.b = USER_BRIGHTNESS_MAX;
        WS2812FX_setBrightness(fc_effect.b);
        rgbw_set_mutil_color(0, RED);
        rgbw_set_mutil_color(1, GREEN);
        rgbw_set_mutil_color(2, BLUE);

        fc_effect.rgbw_scene.c_n = 3;
        fc_effect.custom_index = 11;
    }
    else if (key_v == 9)//关RGBW
    {
        fc_effect.rgbw_on_off_flag = DEVICE_OFF;
    }

    aws_rgb_mode_update(0);
}

// RGBW效果的切换
void rf433_rgbw_change_mode(void)
{
    fc_effect.rgbw_i++;
    fc_effect.rgbw_i %= 10;

    rgbw_app_effect_collections(fc_effect.rgbw_i);
}
#endif

//------------------------------------------------------遥控

extern uint8_t flash_flag;
extern uint8_t flash_flag_1;

enum
{
    AWS_PIXELS_MODE_START = 0,
    AWS_PIXELS_MODE_3COLORS_JUMP = AWS_PIXELS_MODE_START,
    AWS_PIXELS_MODE_7COLORS_BREATHING,
    AWS_PIXELS_MODE_7COLORS_GRADUAL,
    AWS_PIXELS_MODE_3COLORS_METEOR,
    AWS_PIXELS_MODE_7COLORS_METEOR,
    AWS_PIXELS_MODE_6COLORS_RUNNING,
    AWS_PIXELS_MODE_7COLORS_FLASH,
    AWS_PIXELS_MODE_SP1,
    AWS_PIXELS_MODE_SP2,
    AWS_PIXELS_MODE_SP3,
    AWS_PIXELS_MODE_SP4,
    AWS_PIXELS_MODE_SP5,
    AWS_PIXELS_MODE_MUSIC1,
    AWS_PIXELS_MODE_MUSIC2,

    AWS_PIXELS_MODE_MAX,
    AWS_PIXELS_MODE_LAST_ONE = AWS_PIXELS_MODE_MAX - 1,
};

// 幻彩灯动态模式切换
void aws_pixels_dynamic_mode_change(u8 dir)
{
    if (fc_effect.led_on_off_flag == DEVICE_OFF &&
        fc_effect.led1_on_off_flag == DEVICE_OFF)
        return;

    if (fc_effect.Now_state == IS_light_scene ||
        fc_effect.Now_state == IS_light_music) {
        if (dir == CHANGE_DIR_FORWARD) {
            fc_effect.color_i++;
            if (fc_effect.color_i > AWS_PIXELS_MODE_LAST_ONE)
                fc_effect.color_i = AWS_PIXELS_MODE_START;
        } else if (dir == CHANGE_DIR_BACKWARD) {
            if (fc_effect.color_i > AWS_PIXELS_MODE_START)
                fc_effect.color_i--;
            else
                fc_effect.color_i = AWS_PIXELS_MODE_LAST_ONE;
        } else if (dir == CHANGE_DIR_STAND) {
            fc_effect.color_i = fc_effect.color_i;
        }
    } else {
        if (dir == CHANGE_DIR_STAND) {
            return;
        }
    }

    USER_DEBUG_PRINTF("aws_pixels_dynamic_mode_change, color_i = %d",
                      fc_effect.color_i);

    switch (fc_effect.color_i) {
    case 0: // 三色跳变  速度固定 2s跳一下
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        fc_effect.dream_scene.change_type = MODE_JUMP;
        fc_effect.dream_scene.c_n = 3;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 1: // 七色循环呼吸
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        ls_set_color(3, YELLOW);
        ls_set_color(4, CYAN);
        ls_set_color(5, PURPLE);
        ls_set_color(6, WHITE);
        fc_effect.dream_scene.change_type = MODE_MUTIL_C_BREATH;
        fc_effect.dream_scene.c_n = 7;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 2: // 七彩渐变
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        ls_set_color(3, YELLOW);
        ls_set_color(4, CYAN);
        ls_set_color(5, PURPLE);
        ls_set_color(6, WHITE);
        fc_effect.dream_scene.change_type = MODE_MUTIL_C_GRADUAL;
        fc_effect.dream_scene.c_n = 7;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 3: // 三色流星雨
        fc_effect.Now_state = IS_light_scene;
        fc_effect.dream_scene.change_type =
            MODE_SINGLE_METEOR;                 // 变化类型、模式
        fc_effect.dream_scene.direction = 0x00; // 方向
        fc_effect.dream_scene.seg_size = 0x05;  // 段大小
        fc_effect.dream_scene.c_n = 0x03;       // 颜色数量
        fc_effect.dream_scene.rgb[0].r = 0xFF;
        fc_effect.dream_scene.rgb[0].g = 0x00;
        fc_effect.dream_scene.rgb[0].b = 0x00;
        fc_effect.dream_scene.rgb[1].r = 0x00;
        fc_effect.dream_scene.rgb[1].g = 0xFF;
        fc_effect.dream_scene.rgb[1].b = 0x00;
        fc_effect.dream_scene.rgb[2].r = 0x00;
        fc_effect.dream_scene.rgb[2].g = 0x00;
        fc_effect.dream_scene.rgb[2].b = 0xFF;
        break;

    case 4: // 七色流星雨
        fc_effect.Now_state = IS_light_scene;
        fc_effect.dream_scene.change_type =
            MODE_SINGLE_METEOR;                 // 变化类型、模式
        fc_effect.dream_scene.direction = 0x00; // 方向
        fc_effect.dream_scene.seg_size = 0x05;  // 段大小
        fc_effect.dream_scene.c_n = 0x06;       // 颜色数量
        fc_effect.dream_scene.rgb[0].r = 0xFF;
        fc_effect.dream_scene.rgb[0].g = 0x00;
        fc_effect.dream_scene.rgb[0].b = 0x00;
        fc_effect.dream_scene.rgb[1].r = 0x00;
        fc_effect.dream_scene.rgb[1].g = 0xFF;
        fc_effect.dream_scene.rgb[1].b = 0x00;
        fc_effect.dream_scene.rgb[2].r = 0x00;
        fc_effect.dream_scene.rgb[2].g = 0x00;
        fc_effect.dream_scene.rgb[2].b = 0xFF;
        fc_effect.dream_scene.rgb[3].r = 0xFF;
        fc_effect.dream_scene.rgb[3].g = 0x00;
        fc_effect.dream_scene.rgb[3].b = 0xFF;
        fc_effect.dream_scene.rgb[4].r = 0x00;
        fc_effect.dream_scene.rgb[4].g = 0xFF;
        fc_effect.dream_scene.rgb[4].b = 0xFF;
        fc_effect.dream_scene.rgb[5].r = 0xFF;
        fc_effect.dream_scene.rgb[5].g = 0xFF;
        fc_effect.dream_scene.rgb[5].b = 0x00;
        break;

    case 5: // 红绿蓝青紫白 跑动
        fc_effect.Now_state = IS_light_scene;
        fc_effect.dream_scene.change_type = MODE_DOT_RUNNING; // 变化类型、模式
        fc_effect.dream_scene.direction = 0x00;               // 方向
        fc_effect.dream_scene.seg_size = 0x05;                // 段大小
        fc_effect.dream_scene.c_n = 0x07;                     // 颜色数量
        fc_effect.dream_scene.rgb[0].r = 0xFF;
        fc_effect.dream_scene.rgb[0].g = 0x00;
        fc_effect.dream_scene.rgb[0].b = 0x00;
        fc_effect.dream_scene.rgb[1].r = 0x00;
        fc_effect.dream_scene.rgb[1].g = 0xFF;
        fc_effect.dream_scene.rgb[1].b = 0x00;
        fc_effect.dream_scene.rgb[2].r = 0x00;
        fc_effect.dream_scene.rgb[2].g = 0x00;
        fc_effect.dream_scene.rgb[2].b = 0xFF;
        fc_effect.dream_scene.rgb[3].r = 0xFF;
        fc_effect.dream_scene.rgb[3].g = 0x00;
        fc_effect.dream_scene.rgb[3].b = 0xFF;
        fc_effect.dream_scene.rgb[4].r = 0x00;
        fc_effect.dream_scene.rgb[4].g = 0xFF;
        fc_effect.dream_scene.rgb[4].b = 0xFF;
        fc_effect.dream_scene.rgb[5].r = 0xFF;
        fc_effect.dream_scene.rgb[5].g = 0xFF;
        fc_effect.dream_scene.rgb[5].b = 0x00;
        fc_effect.dream_scene.rgb[6].r = 0x00;
        fc_effect.dream_scene.rgb[6].g = 0x00;
        fc_effect.dream_scene.rgb[6].b = 0x00;
        break;

    case 6: // 七色频闪
        ls_set_color(0, BLUE);
        ls_set_color(1, GREEN);
        ls_set_color(2, RED);
        ls_set_color(3, WHITE);
        ls_set_color(4, YELLOW);
        ls_set_color(5, CYAN);
        ls_set_color(6, PURPLE);
        fc_effect.dream_scene.change_type = MODE_STROBE;
        fc_effect.dream_scene.c_n = 7;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 7: // 特殊效果
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        fc_effect.dream_scene.change_type = MODE_OPEN;
        fc_effect.dream_scene.c_n = 3;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 8: // 特殊效果
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        fc_effect.dream_scene.change_type = MODE_CLOSE;
        fc_effect.dream_scene.c_n = 3;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 9: //特殊效果
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        ls_set_color(3, YELLOW);
        ls_set_color(4, CYAN);
        ls_set_color(5, MAGENTA);
        ls_set_color(6, WHITE);
        fc_effect.dream_scene.c_n = 7;
        fc_effect.dream_scene.change_type = MODE_SPECIAL_1;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 10: // 特殊效果
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        ls_set_color(3, YELLOW);
        ls_set_color(4, CYAN);
        ls_set_color(5, MAGENTA);
        ls_set_color(6, WHITE);
        fc_effect.dream_scene.c_n = 7;
        fc_effect.dream_scene.change_type = MODE_SPECIAL_2;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 11: // 特殊效果
        ls_set_color(0, RED);
        ls_set_color(1, GREEN);
        ls_set_color(2, BLUE);
        ls_set_color(3, YELLOW);
        ls_set_color(4, CYAN);
        ls_set_color(5, MAGENTA);
        ls_set_color(6, WHITE);
        fc_effect.dream_scene.c_n = 7;
        fc_effect.dream_scene.change_type = MODE_SPECIAL_3;
        fc_effect.Now_state = IS_light_scene;
        break;

    case 12: // 音乐模式1
        fc_effect.music.m = 8;
        fc_effect.Now_state = IS_light_music;
        break;

    case 13: // 音乐模式2
        fc_effect.music.m = 3;
        fc_effect.Now_state = IS_light_music;
        break;

    default:
        return;
    }

    /* 能量传输请求（0x06 01/00）只由总开机/总关机同步；切情景/音乐不能动 0x06，
       否则段1 会因收不到能量帧而超时清黑。 */
    set_fc_effect();
    save_user_data_area3();
}

//恢复灯光的默认状态
void rf433_reset_mode(void)
{
    USER_DEBUG_PRINTF("%s %d\n", __FUNCTION__, __LINE__);
    // ledreset_f = 0;
    fc_effect.rgbw.r = 0;
    fc_effect.rgbw.g = 0;
    fc_effect.rgbw.b = 0;
    fc_effect.Now_state = IS_light_music;
    fc_effect.custom_index = 10;
    fc_effect.dream_scene.speed = 100;
    fc_effect.speed = 80;
    fc_effect.music.m = 8;
    fc_effect.music.s = 100; //灵敏度
    fc_effect.b = USER_BRIGHTNESS_MAX;
    fc_effect.color_i = 12;
    fc_effect.ex_white_light_power = 0;
    fc_effect.ex_white_light_level = WHITE_LIGHT_MAX_LEVEL;
    uart_update_current_white_light_power(user_ex_white_light_get_power());
    uart_update_current_white_light_level(user_ex_white_light_get_level());
    WS2812FX_setBrightness(fc_effect.b);
    set_fc_effect();
}

//单键亮度调整
void rf433_bright_adjust(void)
{
    static u8 b_f = 1;
    if (b_f) //减少亮度
    {
        bright_sub();
        if (fc_effect.static_mode_brightness <= 1) {
            b_f = 0;
        }
    } else //增加亮度
    {
        bright_plus();
        if (fc_effect.static_mode_brightness >= 8) {
            b_f = 1;
        }
    }
}

//单键速度调整
void rf433_speed_adjust(void)
{
    static u8 speed_f = 1;
    if (speed_f) //减少速度
    {
        speed_slow();

        if (fc_effect.dream_scene.speed >= 500) {
            speed_f = 0;
        }
    } else //增加速度
    {
        speed_fast();

        if (fc_effect.dream_scene.speed <= 50) {
            speed_f = 1;
        }
    }

    /* speed_fast()/speed_slow() 内部已按当前状态重挂效果并补挂段1 */
}

//rgbw灯开关
void rf433_rgbw_switch(void)
{
    if (fc_effect.rgbw_on_off_flag == DEVICE_ON) {
        fc_effect.rgbw_on_off_flag = DEVICE_OFF;
        fc_effect.last_rgbw_on_off_flag = DEVICE_OFF;
    } else {
        fc_effect.rgbw_on_off_flag = DEVICE_ON;
        fc_effect.last_rgbw_on_off_flag = DEVICE_ON;
    }
}

//幻彩灯开关
void rf433_color_switch(void)
{
    if (fc_effect.led_on_off_flag == DEVICE_ON) {
        fc_effect.led_on_off_flag = DEVICE_OFF;
        fc_effect.led1_on_off_flag = DEVICE_OFF;
        fc_effect.last_led_on_off_flag = DEVICE_OFF;
        fc_effect.last_led1_on_off_flag = DEVICE_OFF;
    } else {
        fc_effect.led_on_off_flag = DEVICE_ON;
        fc_effect.led1_on_off_flag = DEVICE_ON;
        fc_effect.last_led_on_off_flag = DEVICE_ON;
        fc_effect.last_led1_on_off_flag = DEVICE_ON;

        aws_pixels_dynamic_mode_change(CHANGE_DIR_STAND);
        aws_pixels_static_mode_change(CHANGE_DIR_STAND);
    }
}

/*************************************************** 自定义效果调度 *****************************************************/
void aws_rgb_mode_update(uint8_t power_sw_flag)
{
    //自定义内置效果，范围从10开始
    if (get_on_off_state()) {
        if (fc_effect.custom_index == 10) //静态颜色
        {
            WS2812FX_setSegment_colorOptions( //设置一段颜色的效果
                USER_SEGMENT0_INDEX,          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &WS2812FX_mode_static,                        //效果
                0,  //颜色，WS2812FX_setColors设置
                0,  //速度
                0); //选项，这里像素点大小：1
            WS2812FX_set_coloQty(
                0,
                fc_effect.rgbw_scene
                    .c_n); // 设置颜色数量  0：第0段   fc_effect.dream_scene.c_n  颜色数量，一个颜色包含（RGB）
            ls_set_colors0(
                1,
                &fc_effect.rgbw); //1:1个颜色    &fc_effect.rgb 这个颜色是什么色
            WS2812FX_start();
        } else if (fc_effect.custom_index == 11) //跳变
        {
            WS2812FX_setSegment_colorOptions(
                USER_SEGMENT0_INDEX,                          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &rgbw_mutil_c_jump,                           //效果
                0,   //颜色，WS2812FX_setColors设置
                500, //速度
                0);  //选项，这里像素点大小：3

            WS2812FX_set_coloQty(0, fc_effect.rgbw_scene.c_n);
            ls_set_colors0(fc_effect.rgbw_scene.c_n, &fc_effect.rgbw_scene.rgb);
            WS2812FX_start();
        } else if (fc_effect.custom_index == 12) //
        {
            WS2812FX_setSegment_colorOptions(
                USER_SEGMENT0_INDEX,                          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &rgbw_mutil_c_gradual,                        //效果
                0,            //颜色，WS2812FX_setColors设置
                10,           //速度
                SIZE_MEDIUM); //选项，这里像素点大小：3,反向/反向

            WS2812FX_set_coloQty(0, fc_effect.rgbw_scene.c_n);
            ls_set_colors0(fc_effect.rgbw_scene.c_n, &fc_effect.rgbw_scene.rgb);
            WS2812FX_start();
        } else if (fc_effect.custom_index == 13) //单色呼吸
        {
            WS2812FX_setSegment_colorOptions(
                USER_SEGMENT0_INDEX,                          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &WS2812FX_mode_breath,                        //效果
                0,                           //颜色，WS2812FX_setColors设置
                fc_effect.dream_scene.speed, //速度
                SIZE_MEDIUM);                //选项，这里像素点大小：3

            WS2812FX_set_coloQty(0, fc_effect.dream_scene.c_n);
            ls_set_colors0(fc_effect.rgbw_scene.c_n, &fc_effect.rgbw_scene.rgb);
            WS2812FX_start();
        } else if (fc_effect.custom_index == 14) //两色渐变
        {
            WS2812FX_setSegment_colorOptions(
                USER_SEGMENT0_INDEX,                          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &WS2812FX_mutil_c_gradual,                    //效果
                0,                           //颜色，WS2812FX_setColors设置
                fc_effect.dream_scene.speed, //速度
                SIZE_MEDIUM);                //选项，这里像素点大小：3,反向/反向

            WS2812FX_set_coloQty(0, fc_effect.dream_scene.c_n);
            ls_set_colors0(fc_effect.rgbw_scene.c_n, &fc_effect.rgbw_scene.rgb);
            WS2812FX_start();
        } else if (fc_effect.custom_index == 15) //标准频闪
        {
            WS2812FX_setSegment_colorOptions(
                USER_SEGMENT0_INDEX,                          // 第N段
                user_led_segments[USER_SEGMENT0_INDEX].start, // 起始位置
                user_led_segments[USER_SEGMENT0_INDEX].end,   // 结束位置
                &WS2812FX_mutil_strobe,                       //效果
                0,                           //颜色，WS2812FX_setColors设置
                fc_effect.dream_scene.speed, //速度
                0);                          //选项，这里像素点大小：3

            WS2812FX_set_coloQty(0, fc_effect.dream_scene.c_n);
            ls_set_colors0(fc_effect.rgbw_scene.c_n, &fc_effect.rgbw_scene.rgb);
            WS2812FX_start();
        }

        // 幻彩是开机
        if (power_sw_flag == 2 && fc_effect.led_on_off_flag == DEVICE_ON) {
            // ledreset_f = 0;
            set_bright(100);
            led_poweron_play();
        }
        if (power_sw_flag == 1 && fc_effect.led_on_off_flag == DEVICE_ON) {
            // ledreset_f = 0;
            set_music_mode(8);
            fc_effect.color_i = 12;
        }
    }
}

void led_scene_special_1(void)
{
    WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &double_bounce_flow,                          //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        FADE_XFAST);                 //选项，这里像素点大小：3,反向/反向

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &fu_double_bounce_flow,                       //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        FADE_SLOW);                  //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

void led_scene_special_2(void)
{
    WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &longmeteor_signle_c,                         //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &f_longmeteor_signle_c,                       //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

void led_scene_special_3(void)
{
    flash_flag = 1;
    flash_flag_1 = 1;
    WS2812FX_stop();
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT1_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT1_INDEX].end,   // 结束位置
        &longmeteor_signle_blink,                     //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        &f_longmeteor_signle_blink,                   //效果
        0,                           //颜色，WS2812FX_setColors设置
        fc_effect.dream_scene.speed, //速度
        0);                          //选项，这里像素点大小：3,反向/反向

    WS2812FX_set_coloQty(1, fc_effect.dream_scene.c_n);
    WS2812FX_set_coloQty(2, fc_effect.dream_scene.c_n);
    ls_set_colors(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);
    ls_set_colors2(fc_effect.dream_scene.c_n, &fc_effect.dream_scene.rgb);

    WS2812FX_start();
    WS2812FX_trigger();
}

/*************************************************** 情景效果调度 *****************************************************/
static void ls_scene_effect(void)
{
    switch (fc_effect.dream_scene.change_type) {
    case MODE_MUTIL_RAINBOW: //彩虹
        strand_rainbow();
        break;
    case MODE_MUTIL_JUMP: //跳变模式
        led_poweron_play();
        break;
    case MODE_MUTIL_BRAETH: //呼吸模式
        strand_breath();
        break;
    case MODE_MUTIL_TWIHKLE: //闪烁模式
        strand_twihkle();
        break;
    case MODE_MUTIL_FLOW_WATER: //流水模式
        strand_flow_water();
        break;
    case MODE_CHAS_LIGHT: //追光模式
        strand_chas_light();
        break;
    case MODE_MUTIL_COLORFUL: //炫彩模式
        strand_colorful();
        break;
    case MODE_MUTIL_SEG_GRADUAL: //渐变模式
        mutil_seg_grandual();
        break;
    case MODE_JUMP: //标准跳变
        led_scene_jump();
        break;
    case MODE_STROBE: //标准频闪
        ls_strobe();
        break;
    case MODE_MUTIL_C_GRADUAL: //多段同时渐变
        led_scene_multi_color_gradual();
        break;
    case MODE_2_C_FIX_FLOW: //两种颜色混色流水
        tow_color_fix_flow();
        break;
    case MODE_SINGLE_FLASH_RANDOM:
        single_c_flash_random();
        break;
    case MODE_SEG_FLASH_RANDOM:
        seg_mutil_c_flash_random();
        break;
    case MODE_SINGLE_C_BREATH: //单色呼吸
        single_c_breath();
        break;
    case MODE_SINGLE_METEOR:
        single_c_meteor(); //单流星
        break;
    case MODE_B_G_METEOR:
        background_meteor();
        break;
    case MODE_OPEN:
        open_mode(); //开幕效果
        break;
    case MODE_CLOSE:
        close_mode(); //闭幕效果
        break;
    case MODE_DOT_RUNNING: //跑动效果
        dot_running();     //
        break;
    case MODE_COLOR_METEOR: //无背景颜色的流星
        color_meteor();
        break;
    case MODE_JUMP_METEORR: //跳变效果的流星
        color_jump_meteor();
        break;
    case MODE_GRADUAL_METEOR: //渐变效果的流星
        color_gradual_meteor();
        break;
    case MODE_RAINBOW_FLOW:
        rainbow_flow();
        break;
    case MODE_MUTIL_C_BREATH:
        mutil_c_breath(); //多色循环呼吸
        break;
    case MODE_REBOUND_FLOW: //反弹流水
        rebound_flow();
        break;
    case MODE_MUTILE_SUPERPOSITION:
        superposition_mutil_effect();
        break;
    case MODE_SPECIAL_1:
        led_scene_special_1();
        break;
    case MODE_SPECIAL_2:
        led_scene_special_2();
        break;
    case MODE_SPECIAL_3:
        led_scene_special_3();
        break;

    default:
        break;
    }
}

/*************************************************** 声控效果调度 *****************************************************/
void music_effect(void)
{
    extern uint16_t music_meteor(void);

    //频谱
    extern uint16_t music_fs(void);
    extern uint16_t music_fs_bc(void);
    extern uint16_t music_fs_green_blue(void);
    extern uint16_t music_fs_green_blue2(void);

    // 节奏
    extern uint16_t music_2_side_oc(void);
    extern uint16_t music_2_side_oc2(void);
    extern uint16_t music_oc_2(void);
    extern uint16_t music_rainbow_flash(void);

    // 滚动
    extern uint16_t music_energy(void);
    extern uint16_t music_multi_c_flow(void);
    extern uint16_t music_meteor(void);

    // 能量
    extern uint16_t music_star(void); //七彩

    extern void set_music_s_m(u8 m);

    void *p = &music_star;
    void *p2 = NULL;
    switch (fc_effect.music.m) {
    case 0: //能量1
        set_music_s_m(0);
        p = &music_star;
        break;
    case 1: //能量2
        set_music_s_m(1);
        p = &music_star;
        break;
    case 2: //能量3
        set_music_s_m(2);
        p = &music_star;
        break;

    case 3: //节奏1
        p = &music_2_side_oc;
        p2 = &music_2_side_oc2;
        break;

    case 4: //节奏2
        p = &music_oc_2;
        break;

    case 5: //节奏3
        p = &music_rainbow_flash;
        break;

    case 6: //频谱1
        p = &music_fs;
        break;
    case 7: //频谱2
        p = &music_fs_bc;
        break;
    case 8: //频谱3
        p = &music_fs_green_blue;
        p2 = &music_fs_green_blue2;
        break;

    case 9: //滚动1
        p = &music_energy;
        break;
    case 10: //滚动2
        p = &music_multi_c_flow;
        break;
    case 11: //滚动3
        p = &music_meteor;
        break;
    }

    /* 没有单独提供第二路效果的模式，两段复用同一个效果
       (效果内部已改成按段相对寻址，两段可以同时跑)。原先 p2 是一个 void 函数的地址，
       导致长边整段没有任何像素输出。 */
    if (p2 == NULL)
        p2 = p;

    /* 2110：段1 由段1专用效果（默认七配色频谱，可回退旧频谱）接管，不再由音乐模式接管。
       这里只装段2，段1 由 set_fc_effect() 末尾的
        mid_spectrum_attach() 统一挂上，避免两处抢同一个段。 */
    // WS2812FX_start();

    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT2_INDEX,                          // 第N段
        user_led_segments[USER_SEGMENT2_INDEX].start, // 起始位置
        user_led_segments[USER_SEGMENT2_INDEX].end,   // 结束位置
        p2,                                           //效果
        WHITE,                     //颜色，WS2812FX_setColors设置
        50,                        //速度
        SIZE_MEDIUM | FADE_XSLOW); //选项，这里像素点大小：3,反向/反向
    WS2812FX_start();
    WS2812FX_trigger();
}

/************************************************** 段1 七配色频谱动画（10 列蛇形灯板） *****************************************************/
#if USER_SEG1_ANIM_ENABLE
/* 10 列蛇形映射表的总颗数（代码常量，不是注释抄写值）；必须与板级段1配置一致 */
#define SEG1_ANIM_TOTAL_LEDS 80
#if USER_WS2812_SEGMENT_1_LEN != SEG1_ANIM_TOTAL_LEDS
#error "USER_WS2812_SEGMENT_1_LEN must equal SEG1_ANIM_TOTAL_LEDS; update seg1_anim_col_h/base and this macro together"
#endif
/*
 * 现场实测确认：段1 为 10 列拱形、灯珠蛇形折叠绕线；列高和列基址见
 * seg1_anim_col_h/base（底部对齐），具体物理索引由 seg1_anim_phys_index() 计算，
 * 本注释不再抄索引范围/颗数。总颗数由 SEG1_ANIM_TOTAL_LEDS 与 USER_WS2812_SEGMENT_1_LEN
 * 的编译期检查保证一致；改段1 颗数时须同步更新映射表和该宏。
 *
 * 行为约定：
 *   - 驱动：主控能量帧（0x04）原始值经设备端 AGC 归一到单值目标 mid_energy_target_q10
 *     （参考近期有效能量，平时慢跟约 2s、大偏离快跟约 0.3s；二次目标曲线平时约 39% 高，
 *     约 1.76 倍参考到满高；强峰目标≥75% 时快升，让 100% 幅度够得着）；
 *     mid_energy_adc<=SEG1_ANIM_ADC_GATE 或停发超 MID_MUSIC_TIMEOUT_MS 整段灭；
 *     旧 0~20 档仅供旧回退/日志；
 *     只做正向柱，10 列共用同一总能量（单值无法分 10 频段，故同比例升降），不读旧 mid_anim，
 *     也不再使用内置合成节拍。
 *   - 配色：七套配色方案作为动画索引（mid_spectrum_i，0 ~ SEG1_ANIM_SCHEME_NUM-1）；
 *     默认 0 经典三段；段1频谱下一款（0x05 0x09）立即切下一索引；30s 到点且段1全黑时自动切；
 *     不做自动换色与中心/镜像等其他形态。
 *   - 显示：柱体只输出高饱和纯色（经典三段=纯绿/纯黄/纯红；其余索引也用纯色，不沿用原稿偏白色值）；
 *     白峰为独立单点：每列只在 pk 行写 1 个纯白像素（该行必须未点亮，不混进柱体、不与柱色叠加），
 *     峰值每 10ms 回落 SEG1_ANIM_PEAK_DECAY_STEP（当前 24/1024）；未点亮行不铺底色（写 0）；无音乐时整段写 0。
 *   - 颜色取配色原 RGB，仍受亮度上限/门控/白光覆盖/静态倍率约束；新代码统一 uint8_t/
 *     uint16_t/uint32_t，局部变量在函数块开头声明。
 */
#define SEG1_ANIM_COL_NUM 10
#define SEG1_ANIM_FRAME_MS 10

/* 每列高度与段1内起始物理索引（底部对齐；偶数列底→顶、奇数列顶→底） */
static const uint8_t seg1_anim_col_h[SEG1_ANIM_COL_NUM] = {4, 7, 8, 10, 11, 11, 10, 8, 7, 4};
static const uint8_t seg1_anim_col_base[SEG1_ANIM_COL_NUM] = {0, 4, 11, 19, 29, 40, 51, 61, 69, 76};

/* 单值能量电平/峰值（Q10，1024=满）；dark=1 表示段1输出已整段清零 */
static uint16_t seg1_anim_level_q10;
static uint16_t seg1_anim_peak_q10;
static uint8_t seg1_anim_dark = 1;

/**
 * @brief 逻辑行列位置换算为段1物理索引
 * @param col 列号（0 为最左列）
 * @param bottom_row 自底向上的行号（0 为最底行）
 * @return 段1内相对物理索引（从0起；偶数列底→顶、奇数列顶→底）
 */
static uint16_t seg1_anim_phys_index(uint8_t col, uint8_t bottom_row)
{
    uint8_t h = seg1_anim_col_h[col];

    if (col & 1) {
        return (uint16_t)(seg1_anim_col_base[col] + (h - 1 - bottom_row));
    }
    return (uint16_t)(seg1_anim_col_base[col] + bottom_row);
}

/**
 * @brief 把 8 位 RGB 三通道拼成 24 位颜色值
 * @param r 红色分量（0~255）
 * @param g 绿色分量（0~255）
 * @param b 蓝色分量（0~255）
 * @return 颜色值（0xRRGGBB）
 */
static uint32_t seg1_anim_rgb(uint8_t r, uint8_t g, uint8_t b)
{
    return ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
}

/**
 * @brief 单通道线性插值（四舍五入）
 * @param a 起点通道值
 * @param b 终点通道值
 * @param t_q10 插值比例（Q10，0~1024）
 * @return 插值后的通道值
 */
static uint8_t seg1_anim_lerp8(uint8_t a, uint8_t b, uint16_t t_q10)
{
    uint32_t v = (uint32_t)a * (1024u - t_q10) + (uint32_t)b * t_q10;

    return (uint8_t)((v + 512u) >> 10);
}

/**
 * @brief 两个 RGB 颜色的线性插值
 * @param a 起点颜色（0xRRGGBB）
 * @param b 终点颜色（0xRRGGBB）
 * @param t_q10 插值比例（Q10，0~1024）
 * @return 插值后的颜色
 */
static uint32_t seg1_anim_lerp(uint32_t a, uint32_t b, uint16_t t_q10)
{
    uint8_t r = seg1_anim_lerp8((uint8_t)(a >> 16), (uint8_t)(b >> 16), t_q10);
    uint8_t g = seg1_anim_lerp8((uint8_t)(a >> 8), (uint8_t)(b >> 8), t_q10);
    uint8_t bl = seg1_anim_lerp8((uint8_t)a, (uint8_t)b, t_q10);

    return seg1_anim_rgb(r, g, bl);
}

/**
 * @brief 两段式配色插值（低半段 c0→c1，高半段 c1→c2）
 * @param c0 起始颜色
 * @param c1 中点颜色
 * @param c2 终点颜色
 * @param pos_q10 归一化高度位置（Q10，0~1024）
 * @return 插值后的颜色
 */
static uint32_t seg1_anim_two_stop(uint32_t c0, uint32_t c1, uint32_t c2, uint16_t pos_q10)
{
    if (pos_q10 < 512u) {
        return seg1_anim_lerp(c0, c1, (uint16_t)(pos_q10 * 2u));
    }
    return seg1_anim_lerp(c1, c2, (uint16_t)((pos_q10 - 512u) * 2u));
}

/**
 * @brief 按 hsv(h,255,255) 计算彩虹渐变色
 * @param h 色相角度（0~359 度）
 * @return 颜色值（0xRRGGBB）
 */
static uint32_t seg1_anim_hsv(uint16_t h)
{
    uint16_t region = h / 60u;
    uint16_t rem = h % 60u;
    uint8_t x = (uint8_t)((region & 1u)
                              ? ((255u * (60u - rem)) / 60u)
                              : ((255u * rem) / 60u));

    switch (region) {
    case 0:
        return seg1_anim_rgb(255, x, 0);
    case 1:
        return seg1_anim_rgb(x, 255, 0);
    case 2:
        return seg1_anim_rgb(0, 255, x);
    case 3:
        return seg1_anim_rgb(0, x, 255);
    case 4:
        return seg1_anim_rgb(x, 0, 255);
    default:
        return seg1_anim_rgb(255, 0, x);
    }
}

/**
 * @brief 经典三段纯色：纯绿→纯黄→纯红（索引0）
 * @param bottom_row 自底向上行号
 * @param cnt 当前列灯珠数
 * @return 该行对应纯色；阈值与预设的 0.34/0.67 等价
 */
static uint32_t seg1_anim_classic_color(uint8_t bottom_row, uint8_t cnt)
{
    if (cnt <= 1) {
        return 0x00FF00; /* 单颗列按 pos=0 取纯绿 */
    }
    if (cnt > 1) {
        if ((uint16_t)bottom_row * 100u < 34u * (cnt - 1)) {
            return 0x00FF00; /* 纯绿 [0,255,0] */
        }
        if ((uint16_t)bottom_row * 100u < 67u * (cnt - 1)) {
            return 0xFFFF00; /* 纯黄 [255,255,0] */
        }
    }
    return 0xFF0000; /* 纯红 [255,0,0] */
}

/**
 * @brief 取指定动画索引与列位置对应的纯色
 * @param scheme 动画索引（0~SEG1_ANIM_SCHEME_NUM-1，顺序同七套配色表）
 * @param bottom_row 自底向上行号
 * @param cnt 当前列灯珠数
 * @return 纯色颜色值；未知索引回退经典三段
 * @note 七套配色均使用纯色/高饱和色，不沿用客户原稿偏白的色值，也不输出白色。
 */
static uint32_t seg1_anim_scheme_color(uint8_t scheme, uint8_t bottom_row, uint8_t cnt)
{
    uint16_t pos_q10 = (cnt > 1)
                           ? (uint16_t)((uint32_t)bottom_row * 1024u / (cnt - 1))
                           : 0;
    uint16_t b = 0;
    uint16_t c = 0;
    uint16_t h = 0;

    switch (scheme) {
    case 1:
        h = (uint16_t)(240u - ((uint32_t)pos_q10 * 240u) / 1024u);
        return seg1_anim_hsv(h);
    case 2:
        return seg1_anim_two_stop(0x0000FF, 0x00FFFF, 0x0080FF, pos_q10);
    case 3:
        return seg1_anim_two_stop(0xA000FF, 0xFF00AA, 0xFF6E00, pos_q10);
    case 4:
        return seg1_anim_two_stop(0xFF0000, 0xFF6400, 0xFFFF00, pos_q10);
    case 5:
        c = (uint16_t)(80u + ((uint32_t)pos_q10 * 175u) / 1024u);
        return seg1_anim_rgb(0, (uint8_t)c, (uint8_t)c);
    case 6:
        b = (uint16_t)(80u + ((uint32_t)pos_q10 * 175u) / 1024u);
        return seg1_anim_rgb(0, 0, (uint8_t)b);
    default:
        return seg1_anim_classic_color(bottom_row, cnt);
    }
}

/**
 * @brief 计算单颗灯珠颜色（纯色柱/独立白峰单点/未点亮熄灭）
 * @param scheme 动画索引
 * @param row 自底向上行号
 * @param cnt 当前列灯珠数
 * @param lit 当前列点亮行数
 * @param pk 当前列峰值行号
 * @return 24 位颜色：柱色/纯白单点/0；白峰仅在未点亮行替换，不与柱色叠加
 */
static uint32_t seg1_anim_pixel_color(uint8_t scheme, uint8_t row, uint8_t cnt,
                                      uint16_t lit, uint16_t pk)
{
    if (row < lit) {
        return seg1_anim_scheme_color(scheme, row, cnt);
    }
    if (row == pk && pk > 0) {
        return 0xFFFFFF; /* 独立白峰单点：该行不亮柱色，纯白不叠加/不混色 */
    }
    return 0; /* 未点亮不铺底色：避免叠加后整颗灯泛白 */
}

/**
 * @brief 把当前单值电平/峰值按列映射写成整段像素
 * @param scheme 动画索引（配色）
 * @note 仅写段1（USER_SEGMENT1_START 起 USER_WS2812_SEGMENT_1_LEN 颗）
 */
static void seg1_anim_draw(uint8_t scheme)
{
    uint8_t col;
    uint8_t cnt;
    uint8_t row;
    uint16_t lit;
    uint16_t pk;
    uint16_t phys;

    for (col = 0; col < SEG1_ANIM_COL_NUM; col++) {
        cnt = seg1_anim_col_h[col];
        lit = (uint16_t)(((uint32_t)seg1_anim_level_q10 * cnt + 512u) >> 10);
        pk = (uint16_t)(((uint32_t)seg1_anim_peak_q10 * cnt + 512u) >> 10);
        if (lit > cnt) {
            lit = cnt;
        }
        if (pk > cnt) {
            pk = cnt;
        }
        for (row = 0; row < cnt; row++) {
            phys = seg1_anim_phys_index(col, row);
            Adafruit_NeoPixel_setPixelColor(
                (uint16_t)(USER_SEGMENT1_START + phys),
                seg1_anim_pixel_color(scheme, row, cnt, lit, pk));
        }
    }
}

/**
 * @brief 段1 七配色频谱动画帧：按单值 AGC 目标更新电平/峰值并输出
 * @return 下一帧间隔（SEG1_ANIM_FRAME_MS）
 * @note 目标由 mid_music_update() 内的设备端 AGC 生成：近期有效能量参考归一，
 *       target 取 mid_energy_target_q10（二次曲线；近期平均约 39% 高、约 1.76 倍参考满高）；
 *       每 10ms 上升按 SEG1_ANIM_ATTACK_STEP，强峰（target≥SEG1_ANIM_ATTACK_FAST_FROM）改用
 *       SEG1_ANIM_ATTACK_FAST_STEP 快升；回落按 SEG1_ANIM_RELEASE_STEP；峰值每 10ms 回落
 *       SEG1_ANIM_PEAK_DECAY_STEP；adc<=SEG1_ANIM_ADC_GATE（含 0）或停发超 MID_MUSIC_TIMEOUT_MS
 *       整段清 0 并置 dark；10 列共用同一电平；白峰是独立单点（不与柱色叠加），无底色。
 */
static uint16_t seg1_anim_effect(void)
{
    uint16_t old;
    uint16_t target;
    uint16_t attack_step;
    uint16_t next;
    uint16_t p;

    if (mid_energy_adc <= SEG1_ANIM_ADC_GATE ||
        mid_music_idle_ms >= MID_MUSIC_TIMEOUT_MS) {
        seg1_anim_level_q10 = 0;
        seg1_anim_peak_q10 = 0;
        seg1_anim_dark = 1;
        Adafruit_NeoPixel_fill(0, USER_SEGMENT1_START, USER_WS2812_SEGMENT_1_LEN);
        return SEG1_ANIM_FRAME_MS;
    }

    target = mid_energy_target_q10;
    if (target > 1024u) {
        target = 1024u;
    }
    old = seg1_anim_level_q10;
    if (target > old) {
        attack_step = (target >= SEG1_ANIM_ATTACK_FAST_FROM)
                          ? SEG1_ANIM_ATTACK_FAST_STEP
                          : SEG1_ANIM_ATTACK_STEP;
        next = (uint16_t)(((uint32_t)old * (1024u - attack_step) +
                           (uint32_t)target * attack_step + 512u) >>
                          10);
    } else {
        next = (uint16_t)(((uint32_t)old * (1024u - SEG1_ANIM_RELEASE_STEP) +
                           (uint32_t)target * SEG1_ANIM_RELEASE_STEP + 512u) >>
                          10);
    }
    if (next > 1024u) {
        next = 1024u;
    }
    seg1_anim_level_q10 = next;
    if (next > seg1_anim_peak_q10) {
        seg1_anim_peak_q10 = next;
    } else {
        p = (seg1_anim_peak_q10 > SEG1_ANIM_PEAK_DECAY_STEP)
                ? (uint16_t)(seg1_anim_peak_q10 - SEG1_ANIM_PEAK_DECAY_STEP)
                : 0;
        if (p < next) {
            p = next;
        }
        seg1_anim_peak_q10 = p;
    }
    seg1_anim_dark = 0;
    seg1_anim_draw(mid_spectrum_i);
    return SEG1_ANIM_FRAME_MS;
}

/**
 * @brief 查询段1是否已整段熄灭
 * @return 1=整段已清 0（无能量/超时）；0=正在显示（有能量）
 * @note 供 mid_music_tick() 的 30s 自动切换索引判断。
 */
uint8_t seg1_anim_is_dark(void)
{
    return seg1_anim_dark;
}
#endif /* USER_SEG1_ANIM_ENABLE */


/************************************************** MT2110：段1 效果挂载 *****************************************************/

/*
 * 把段1（颗数由 USER_WS2812_SEGMENT_1_LEN 决定）挂成当前效果：默认七配色频谱；关闭 USER_SEG1_ANIM_ENABLE
 * 时回退旧 5 款频谱（mid_spectrum_effect）。
 * 必须在每轮效果装配之后调用一次：情景的 14 档、音乐模式的 12 档都只负责段2，
 * 段1 统一由这里接管，这样“段1始终由专用效果控制”只有一处实现。
 *
 * 先 removeActiveSegment 再 setSegment：段1 万一还被别的效果占着（例如开机动画、
 * 或者调速度那条直接调 ls_scene_effect() 的路径），先失活才能干净地换过来。
 */
void mid_spectrum_attach(void)
{
    WS2812FX_removeActiveSegment(USER_SEGMENT1_INDEX);

#if USER_SEG1_ANIM_ENABLE
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX, user_led_segments[USER_SEGMENT1_INDEX].start,
        user_led_segments[USER_SEGMENT1_INDEX].end, &seg1_anim_effect, 0,
        SEG1_ANIM_FRAME_MS, SIZE_MEDIUM);
#else
    WS2812FX_setSegment_colorOptions(
        USER_SEGMENT1_INDEX, user_led_segments[USER_SEGMENT1_INDEX].start,
        user_led_segments[USER_SEGMENT1_INDEX].end, &mid_spectrum_effect, 0,
        10, // 10ms 一帧，跟能量帧同节拍
        SIZE_MEDIUM);
#endif

#if USER_DEBUG_LOG_ENABLE
    // USER_DEBUG_PRINTF("ATTACH seg1=%u..%u(len%u) seg2=%u..%u(len%u) total=%u\n",
    //                   user_led_segments[USER_SEGMENT1_INDEX].start,
    //                   user_led_segments[USER_SEGMENT1_INDEX].end,
    //                   USER_WS2812_SEGMENT_1_LEN,
    //                   user_led_segments[USER_SEGMENT2_INDEX].start,
    //                   user_led_segments[USER_SEGMENT2_INDEX].end,
    //                   USER_WS2812_SEGMENT_2_LEN, fc_effect.led_num);
#endif

    /* 只复位/触发段1：不调用全局 WS2812FX_start()/trigger()，避免清掉或提前推进段2。 */
    WS2812FX_resetSegmentRuntime(USER_SEGMENT1_INDEX);
    WS2812FX_triggerSegment(USER_SEGMENT1_INDEX);
}

/************************************************** 段1 单灯索引诊断模式 *****************************************************/
#if USER_SEG1_ORDER_TEST_ENABLE
/*
 * 上电自动运行的单灯索引测试：不经过 WS2812FX_service()，直接写像素缓冲并 show，
 * 因此不受主控开机命令/情景/音乐/开机动画影响；整灯只有 1 颗测试灯被点亮。
 * 索引 0 → 最后 → 0 往返；端点白，上行为绿，下行为蓝；每步 USER_SEG1_ORDER_TEST_STEP_MS。
 * 扫描范围按板级 USER_WS2812_SEGMENT_1_LEN（颗数由板级配置决定，不写死）。
 */
static uint16_t seg1_order_test_idx;
static uint8_t seg1_order_test_rev;
static uint32_t seg1_order_test_last_ms;

/**
 * @brief 诊断索引前进一步（0→末尾→0 往返）
 * @note 索引到达两端后反转方向，不在此处输出/打日志。
 */
static void seg1_order_test_advance(void)
{
    uint16_t last = (uint16_t)(USER_WS2812_SEGMENT_1_LEN - 1);

    if (last == 0) {
        seg1_order_test_idx = 0;
        seg1_order_test_rev = 0;
        return;
    }

    if (!seg1_order_test_rev) {
        if (seg1_order_test_idx >= last) {
            seg1_order_test_rev = 1;
            seg1_order_test_idx = (uint16_t)(last - 1);
        } else {
            seg1_order_test_idx++;
        }
    } else {
        if (seg1_order_test_idx == 0) {
            seg1_order_test_rev = 0;
            seg1_order_test_idx = 1;
        } else {
            seg1_order_test_idx--;
        }
    }
}

/**
 * @brief 打印当前诊断索引/全局灯号/方向
 * @note 仅 USER_DEBUG_LOG_ENABLE=1 时输出；方向 up=正向上行绿，down=反向下行蓝。
 */
static void seg1_order_test_log(void)
{
#if USER_DEBUG_LOG_ENABLE
    USER_DEBUG_PRINTF("SEG1 order idx=%u/%u led=%u dir=%s\n",
                      (unsigned)seg1_order_test_idx,
                      (unsigned)(USER_WS2812_SEGMENT_1_LEN - 1),
                      (unsigned)(USER_SEGMENT1_START + seg1_order_test_idx),
                      seg1_order_test_rev ? "down" : "up");
#endif
}

/**
 * @brief 输出当前单颗诊断灯并屏蔽其他段
 * @note 主控命令/VM 残留可能改开关；此处每帧强制只有段1 的当前索引灯亮；
 *       旁路 WS2812FX_service() 时库全局 _seg 为 NULL，故直接写 NeoPixel 缓冲。
 */
static void seg1_order_test_output(void)
{
    uint16_t last = (uint16_t)(USER_WS2812_SEGMENT_1_LEN - 1);
    uint32_t color;

    /* 诊断模式最高优先级：主控命令或 VM 残留状态不能把别的灯点亮 */
    fc_effect.rgbw_on_off_flag = DEVICE_OFF;
    fc_effect.led1_on_off_flag = DEVICE_OFF;
    fc_effect.led_on_off_flag = DEVICE_ON;
    fc_effect.Now_state = IS_light_music; /* 避免 ws2812_drive 的静态模式再缩放 */
    fc_effect.b = USER_BRIGHTNESS_MAX;
#if WHITE_LIGHT_EX_ENABLE
    fc_effect.ex_white_light_power = 0; /* 白光覆盖会把段1整段填白 */
#endif
    WS2812FX_setBrightness(fc_effect.b);

    Adafruit_NeoPixel_clear();
    if (seg1_order_test_idx == 0 || seg1_order_test_idx == last) {
        color = 0xFFFFFF; /* 端点白 */
    } else if (seg1_order_test_rev) {
        color = 0x0000FF; /* 反向下行蓝 */
    } else {
        color = 0x00FF00; /* 正向上行绿 */
    }
    /* 诊断模式旁路了 WS2812FX_service()，库全局 _seg 为 NULL；
       WS2812FX_setPixelColor() 的 IS_GAMMA 宏会解引用 _seg->options，
       因此这里直接写 NeoPixel 缓冲（同样经过亮度缩放与 RGB 顺序处理）。 */
    Adafruit_NeoPixel_setPixelColor(
        (uint16_t)(USER_SEGMENT1_START + seg1_order_test_idx), color);
    WS2812FX_show();
}

/**
 * @brief 诊断模式入口：复位索引/计时并输出第一颗
 * @note 上电由 app_main 调用；不依赖主控总开机命令。
 */
void seg1_order_test_begin(void)
{
    seg1_order_test_idx = 0;
    seg1_order_test_rev = 0;
    seg1_order_test_last_ms = HAL_GetTick();

    USER_DEBUG_PRINTF("SEG1 order test: count=%u first_led=%u last_led=%u "
                      "step=%ums\n",
                      (unsigned)USER_WS2812_SEGMENT_1_LEN,
                      (unsigned)USER_SEGMENT1_START,
                      (unsigned)(USER_SEGMENT1_START +
                                 USER_WS2812_SEGMENT_1_LEN - 1),
                      (unsigned)USER_SEG1_ORDER_TEST_STEP_MS);
    seg1_order_test_log();
    seg1_order_test_output();
}

/**
 * @brief 诊断模式 10ms 轮询：按 STEP_MS 步进索引并输出
 * @note 由 app_main 在诊断开关=1 时每 10ms 调用；与正常 WS2812FX_service 互斥。
 */
void seg1_order_test_tick(void)
{
    uint32_t now = HAL_GetTick();

    if ((uint32_t)(now - seg1_order_test_last_ms) >=
        (uint32_t)USER_SEG1_ORDER_TEST_STEP_MS) {
        seg1_order_test_last_ms = now;
        seg1_order_test_advance();
        seg1_order_test_log();
    }
    seg1_order_test_output();
}
#endif /* USER_SEG1_ORDER_TEST_ENABLE */

/************************************************** 总效果调度函数 *****************************************************/
u8 music_flag = 1;

void set_fc_effect(void)
{
#if USER_DEBUG_LOG_ENABLE
    USER_DEBUG_PRINTF("SET state=%u color_i=%u b=%u sbr=%u spd=%u on=%u led=%u "
                      "led1=%u rgbw=%u\n",
                      (uint8_t)fc_effect.Now_state, fc_effect.color_i,
                      fc_effect.b, fc_effect.static_mode_brightness,
                      fc_effect.dream_scene.speed, fc_effect.on_off_flag,
                      fc_effect.led_on_off_flag, fc_effect.led1_on_off_flag,
                      fc_effect.rgbw_on_off_flag);
#endif

    if (fc_effect.on_off_flag == DEVICE_ON) {
        /* 切换效果前先清干净：让上一效果的所有段失活 + 清空像素缓冲(不发帧，不会闪黑)，
           否则没被新效果重新配置的段会继续跑上一个动画，或新效果首帧只画一部分时露出旧颜色 */
        WS2812FX_clearAllSegments();

        switch (fc_effect.Now_state) {
        case IS_light_scene:
            USER_DEBUG_PRINTF("当前效果状态: 炫彩情景");
            break;
        case ACT_TY_PAIR:
            USER_DEBUG_PRINTF("当前效果状态: 配对效果");
            break;
        case ACT_CUSTOM:
            USER_DEBUG_PRINTF("当前效果状态: 自定义效果");
            break;
        case IS_light_music:
            USER_DEBUG_PRINTF("当前效果状态: 音乐律动");
            break;
        case IS_smear_adjust:
            USER_DEBUG_PRINTF("当前效果状态: 涂抹功能");
            break;
        case IS_STATIC:
            USER_DEBUG_PRINTF("当前效果状态: 静态模式");
            break;
        default:
            USER_DEBUG_PRINTF("当前效果状态: 其他");
            break;
        }

        switch (fc_effect.Now_state) {
        case IS_light_scene:
            music_flag = 0;
            clean_period_cnt(); //计时清零，切换效果时立即执行效果
            set_bright(100);
            ls_scene_effect();
            /* code */
            break;
        case ACT_TY_PAIR:
            // 配对完成，要恢复fc_effect.Now_state
            break;
        case ACT_CUSTOM:
            /* code */
            break;
        case IS_light_music:
            music_flag = 1;
            set_bright(100);
            /* code */
            music_effect();
            break;
        case IS_smear_adjust:
            break;
        case IS_STATIC:
            music_flag = 0;
            static_mode();
            break;

        default:
            break;
        }

        /* 2110：无论上面装配的是情景、音乐还是静态，段1 都固定由段1专用效果接管
           （默认七配色频谱，关闭宏时回退旧 5 款）。
           开机动画走的是 led_poweron_play()，不经过这里，所以上电那段
           段1仍然跟着红→绿→蓝跳。 */
        mid_spectrum_attach();
    }
}

/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/
#if WHITE_LIGHT_EX_ENABLE

void user_ex_white_light_set_power(uint8_t power)
{
    fc_effect.ex_white_light_power = power;
}

void user_ex_white_light_switch_power(void)
{
    fc_effect.ex_white_light_power ^= 1;
}

void user_ex_white_light_set_level(uint32_t level)
{
    fc_effect.ex_white_light_level = level;
}

uint8_t user_ex_white_light_get_power(void)
{
    return fc_effect.ex_white_light_power;
}

uint32_t user_ex_white_light_get_level(void)
{
    return fc_effect.ex_white_light_level;
}
#endif
