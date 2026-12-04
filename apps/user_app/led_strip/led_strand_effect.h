#ifndef led_strand_effect_h
#define led_strand_effect_h
#include "cpu.h"
#include "led_strip_sys.h"
#include "WS2812FX.H" 

#include "one_wire.h"
#define MAX_SMEAR_LED_NUM 48  //最多48个灯/48段


/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/
#define WHITE_LIGHT_EX_ENABLE       1
#define WHITE_LIGHT_MAX_LEVEL       8
/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/


//当前模式枚举
typedef enum
{
  ACT_TY_PAIR,          //配对效果
  ACT_CUSTOM,           //自定义效果
  IS_STATIC,            //静态模式
  IS_light_music = 27,    //音乐律动
  IS_light_scene = 56,   //炫彩情景
  IS_smear_adjust = 59  //涂抹功能


} Now_state_e;

//涂抹工具
typedef enum
{
  IS_drum = 1,  //油桶
  IS_pen = 2,   //画笔
  IS_eraser = 3 //橡皮檫
} smear_tool_e;

//方向
typedef enum
{
  IS_forward = 0, //正向
  IS_back = 16    //反向
} direction_e;

//变化方式
typedef enum
{
  MODE_MUTIL_RAINBOW = 2,           //彩虹(多段颜色)
  MODE_MUTIL_JUMP = 10,             //跳变模式(多段颜色)
  MODE_MUTIL_BRAETH = 11,           //呼吸模式(多段颜色)
  MODE_MUTIL_TWIHKLE = 12,          //闪烁模式(多段颜色)
  MODE_MUTIL_FLOW_WATER = 13,       //流水模式(多段颜色)
  MODE_CHAS_LIGHT = 14,             //追光模式
  MODE_MUTIL_COLORFUL = 15,         //炫彩模式(多段颜色)
  MODE_MUTIL_SEG_GRADUAL = 16,      //渐变模式(多段颜色)
  MODE_JUMP,                        //标准跳变
  MODE_STROBE,                      //频闪，颜色之间插入黑mode
  MODE_MUTIL_C_GRADUAL,             //多种颜色切换整条渐变
  MODE_2_C_FIX_FLOW,                //两种颜色混合流水，渐变色流水
  MODE_SINGLE_FLASH_RANDOM = 21 ,   //单点，单色随机闪现
  MODE_SEG_FLASH_RANDOM = 22,       //从的颜色池抽取颜色闪现，以段为单位，闪现位置随机
  MODE_SINGLE_METEOR = 23,          //流星效果
  MODE_SINGLE_C_BREATH = 24,        //单色呼吸
  MODE_B_G_METEOR = 25,             //带背景色流星
  MODE_OPEN = 26,                   //开幕式
  MODE_CLOSE = 27,                  //闭幕式
  MODE_DOT_RUNNING = 28,            //多个点跑马 ，点和点直接固定间隔5，支持每个点不同颜色，支持设置背景色
  MODE_DOT_RUNNING_COLLECTIONS = 29,  //跑马集合模式
  MODE_SINGLE_SUPERPOSITION = 30,         //单色堆积
  MODE_B_G_SUPERPOSITION = 31,         //带底色堆积
  MODE_MUTILE_SUPERPOSITION = 32,       //多色堆积，不灭
  MODE_BREATH_W,                    //W通道呼吸 
  MODE_GRADUAL,                     //标准渐变，彩虹颜色
  MODE_MUTIL_C_BREATH,
  MODE_COLOR_METEOR ,               //无背景色，指定颜色的流星
  MODE_JUMP_METEORR ,               //跳变效果的流星
  MODE_GRADUAL_METEOR ,             //渐变效果的流星
  MODE_RAINBOW_FLOW ,


  MODE_REBOUND_FLOW = 101,
  MODE_SPECIAL_1 = 102,
  MODE_SPECIAL_2 = 103,
  MODE_SPECIAL_3 = 104,



} change_type_e;

#pragma pack (1)
/*----------------------------静态模式结构体----------------------------------*/
  

/*----------------------------幻彩情景结构体----------------------------------*/
typedef struct
{
  change_type_e change_type;  //变化类型、模式
  direction_e direction; 
  unsigned char seg_size;     //段大小
  unsigned char c_n;          //颜色数量
  color_t rgb[MAX_NUM_COLORS];
  unsigned short speed;       //由档位决定 
} dream_scene_t;


/*----------------------------音乐律动灵敏度结构体----------------------------------*/
typedef struct
{
  unsigned char m;  //模式
  unsigned char s;  //灵敏度
  unsigned char m_type;  //区分音乐的模式，手机麦或者外麦
}music_t;

/*----------------------------幻彩灯串效果大结构体----------------------------------*/
typedef struct
{
  unsigned char on_off_flag;            //开关状态
  unsigned char rgbw_on_off_flag : 4;   //RGBW开关状态
  unsigned char led_on_off_flag : 4;    //幻彩开关状态
  unsigned char led1_on_off_flag : 4;
  unsigned char last_rgbw_on_off_flag : 4;  //RGBW开关状态
  unsigned char last_led_on_off_flag : 4;   //幻彩开关状态
  unsigned char last_led1_on_off_flag : 4;

  unsigned short led_num;       //灯点数

  color_t rgbw;                 //七彩灯静态
  unsigned char b;              //亮度
  unsigned char speed;          //8档
  unsigned char sequence;       //RGB通道顺序
  Now_state_e Now_state;        //当前运行模式
  Now_state_e dream_Now_state;   //幻彩当前运行模式

  unsigned char color_i;
  unsigned char huancai_color_i;
  unsigned char rgbw_i;
  dream_scene_t dream_scene;    //幻彩情景
  dream_scene_t rgbw_scene;    //七彩情景
 

  u8 music_mode;
  music_t music;                //音乐
  u8 custom_index;               //自定义模式
 
  unsigned char mode_cycle;     //1:模式完成一个循环。0：正在跑，和meteor_period搭配用   流星
  u16 period_cnt;               //ms,运行时的计数器   流星
  unsigned char meteor_period;  //周期值，单位秒   流星

  u8 static_mode_brightness;
  unsigned short led_num_max;   //灯点数最大限制

#if WHITE_LIGHT_EX_ENABLE
  u8 ex_white_light_power;
  u8 ex_white_light_level;
#endif

} fc_effect_t;

#pragma pack ()

extern fc_effect_t fc_effect;

void effect_smear_adjust_updata(smear_tool_e tool, hsv_t *colour,unsigned short *led_place);

void set_fc_effect(void);

void full_color_init(void);
void fc_led_num_fix(void);
void soft_turn_off_lights(void); //软关灯处理
void soft_turn_on_the_light(void) ;  //软开灯处理
void ls_set_speed(uint8_t s);
void ls_set_color(uint8_t n, uint32_t c);
void fc_static_effect(u8 n);
void ls_set_colors(uint8_t n, color_t *c);

void aws_rgb_mode_update(uint8_t power_sw_flag);


/************************************************** MT2110：中间段（段1）频谱 *****************************************************/
/*
 * 2100 的"音乐模式"会把段1、段2 一起挂频谱；2110 把中间段独立出来，只有这 5 款，
 * 与情景的 14 档互不影响。详见 ws2812fx_effect.c 末尾的 mid_spectrum_effect()。
 */
#define MID_SPEC_STYLE_NUM      5       /* 方案一~方案五 */
#define MID_MUSIC_TIMEOUT_MS    500     /* 超过这个时间没有能量帧就整段全黑 */
#define MID_SPEC_ROTATE_MS      30000   /* 自动轮播间隔；到点后等频谱段全黑才真正换款 */
#define MID_HOLD_MS             100     /* 没有新能量超过这个时间就开始回落（不再定格） */

/* 满格基准：
   MID_GAIN_ADAPTIVE = 0  固定分档（默认），level 到 MID_SPEC_FULL_LEVEL 就满格
   MID_GAIN_ADAPTIVE = 1  自适应：按最近几秒的峰值归一，峰那一帧一定满格
   注意：自适应等于自动音量，小声也会满格；要"声音大灯才高"就保持 0 */
#define MID_GAIN_ADAPTIVE       0
#if MID_GAIN_ADAPTIVE
#define MID_SPEC_FULL_LEVEL     20      /* 自适应：峰值 = 满格 */
#define MID_ADC_FLOOR           200     /* 底噪门限，低于它按静音处理 */
#define MID_PEAK_DECAY          512     /* 峰值每 10ms 衰减 1/512，约 3.5s 半衰 */
#else
#define MID_SPEC_FULL_LEVEL     12      /* 固定：level 12~20 都满格（日志实测推荐值） */
#endif

/* 柱子按多少颗映射：
   物理颗数暂时不确定（中间段实测 ≥30、可能 40），段长 USER_WS2812_SEGMENT_1_LEN 按最大值配，
   保证每一颗灯都被写（写少了多出来的灯会保留上电随机色）；柱高只按这个值映射，
   多出来的坑位一直黑着，不影响观感。物理确认后把它改成实际颗数即可。 */
#define MID_SPEC_BAR_LEN        30
/* 柱子至少这么高才画白色峰值点：太矮时一颗白点浮在顶上，低能量时整段看着发白 */
#define MID_SPEC_PEAK_MIN_H     6

extern u8  mid_music_level;             /* 0~20 档，主控串口 0x0400 音乐能量换算后的档位 */
extern u16 mid_music_idle_ms;           /* 距上一帧能量信号的 10ms 计数 */
extern u8  mid_spectrum_i;              /* 当前频谱款式 0~4 */
extern uint16_t mid_dbg_adc;                 /* 最近一帧原始能量，仅调试打印用 */
extern uint16_t mid_peak_adc;                /* 自适应满格基准（MID_GAIN_ADAPTIVE=1 时用） */

void mid_music_feed(u8 level);          /* 收到能量帧时调用，刷新档位并清空闲计数 */
void mid_music_update(u16 adc);         /* 串口 0x04 能量原值 → 0~20 档 → feed（led_strip_voice.c） */
void mid_music_tick(void);              /* 10ms 节拍里累加空闲时间 */
void mid_spectrum_style_next(void);     /* 切下一款（串口 0x05 0x09） */
u8   mid_spectrum_get_style(void);
u16  mid_spectrum_effect(void);         /* 段1 的效果函数本体 */
void mid_spectrum_attach(void);         /* 把段1 挂成频谱（每次装配效果后调用） */


/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/
void user_ex_white_light_set_power(uint8_t power);
void user_ex_white_light_switch_power(void);
void user_ex_white_light_set_level(uint32_t level);
uint8_t user_ex_white_light_get_power(void);
uint32_t user_ex_white_light_get_level(void);

void uart_update_current_white_light_level(u8 level);
void uart_update_current_white_light_power(u8 power);
/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/

#endif
