#ifndef led_strand_effect_h
#define led_strand_effect_h
#include "cpu.h"
#include "led_strip_sys.h"
#include "WS2812FX.H"

#include "one_wire.h"

/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/
#define WHITE_LIGHT_EX_ENABLE 1
#define WHITE_LIGHT_MAX_LEVEL 8
/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/

//当前模式枚举
typedef enum
{
    ACT_TY_PAIR,         //配对效果
    ACT_CUSTOM,          //自定义效果
    IS_STATIC,           //静态模式
    IS_light_music = 27, //音乐律动
    IS_light_scene = 56, //炫彩情景
    IS_smear_adjust = 59 //涂抹功能

} Now_state_e;

//方向
typedef enum
{
    IS_forward = 0, //正向
    IS_back = 16    //反向
} direction_e;

//变化方式
typedef enum
{
    MODE_MUTIL_RAINBOW = 2,        //彩虹(多段颜色)
    MODE_MUTIL_JUMP = 10,          //跳变模式(多段颜色)
    MODE_MUTIL_BRAETH = 11,        //呼吸模式(多段颜色)
    MODE_MUTIL_TWIHKLE = 12,       //闪烁模式(多段颜色)
    MODE_MUTIL_FLOW_WATER = 13,    //流水模式(多段颜色)
    MODE_CHAS_LIGHT = 14,          //追光模式
    MODE_MUTIL_COLORFUL = 15,      //炫彩模式(多段颜色)
    MODE_MUTIL_SEG_GRADUAL = 16,   //渐变模式(多段颜色)
    MODE_JUMP,                     //标准跳变
    MODE_STROBE,                   //频闪，颜色之间插入黑mode
    MODE_MUTIL_C_GRADUAL,          //多种颜色切换整条渐变
    MODE_2_C_FIX_FLOW,             //两种颜色混合流水，渐变色流水
    MODE_SINGLE_FLASH_RANDOM = 21, //单点，单色随机闪现
    MODE_SEG_FLASH_RANDOM =
        22,                  //从的颜色池抽取颜色闪现，以段为单位，闪现位置随机
    MODE_SINGLE_METEOR = 23, //流星效果
    MODE_SINGLE_C_BREATH = 24, //单色呼吸
    MODE_B_G_METEOR = 25,      //带背景色流星
    MODE_OPEN = 26,            //开幕式
    MODE_CLOSE = 27,           //闭幕式
    MODE_DOT_RUNNING =
        28, //多个点跑马 ，点和点直接固定间隔5，支持每个点不同颜色，支持设置背景色
    MODE_DOT_RUNNING_COLLECTIONS = 29, //跑马集合模式
    MODE_SINGLE_SUPERPOSITION = 30,    //单色堆积
    MODE_B_G_SUPERPOSITION = 31,       //带底色堆积
    MODE_MUTILE_SUPERPOSITION = 32,    //多色堆积，不灭
    MODE_BREATH_W,                     //W通道呼吸
    MODE_GRADUAL,                      //标准渐变，彩虹颜色
    MODE_MUTIL_C_BREATH,
    MODE_COLOR_METEOR,   //无背景色，指定颜色的流星
    MODE_JUMP_METEORR,   //跳变效果的流星
    MODE_GRADUAL_METEOR, //渐变效果的流星
    MODE_RAINBOW_FLOW,

    MODE_REBOUND_FLOW = 101,
    MODE_SPECIAL_1 = 102,
    MODE_SPECIAL_2 = 103,
    MODE_SPECIAL_3 = 104,

} change_type_e;

#pragma pack(1)
/*----------------------------静态模式结构体----------------------------------*/

/*----------------------------幻彩情景结构体----------------------------------*/
typedef struct
{
    change_type_e change_type; //变化类型、模式
    direction_e direction;
    unsigned char seg_size; //段大小
    unsigned char c_n;      //颜色数量
    color_t rgb[MAX_NUM_COLORS];
    unsigned short speed; //由档位决定
} dream_scene_t;

/*----------------------------音乐律动灵敏度结构体----------------------------------*/
typedef struct
{
    unsigned char m;      //模式
    unsigned char s;      //灵敏度
    unsigned char m_type; //区分音乐的模式，手机麦或者外麦
} music_t;

/*----------------------------幻彩灯串效果大结构体----------------------------------*/
typedef struct
{
    unsigned char on_off_flag;          //开关状态
    unsigned char rgbw_on_off_flag : 4; //RGBW开关状态
    unsigned char led_on_off_flag : 4;  //幻彩开关状态
    unsigned char led1_on_off_flag : 4;
    unsigned char last_rgbw_on_off_flag : 4; //RGBW开关状态
    unsigned char last_led_on_off_flag : 4;  //幻彩开关状态
    unsigned char last_led1_on_off_flag : 4;

    unsigned short led_num; //灯点数

    color_t rgbw;                //七彩灯静态
    unsigned char b;             //亮度
    unsigned char speed;         //8档
    unsigned char sequence;      //RGB通道顺序
    Now_state_e Now_state;       //当前运行模式
    Now_state_e dream_Now_state; //幻彩当前运行模式

    unsigned char color_i;
    unsigned char huancai_color_i;
    unsigned char rgbw_i;
    dream_scene_t dream_scene; //幻彩情景
    dream_scene_t rgbw_scene;  //七彩情景

    u8 music_mode;
    music_t music;   //音乐
    u8 custom_index; //自定义模式

    unsigned char
        mode_cycle; //1:模式完成一个循环。0：正在跑，和meteor_period搭配用   流星
    u16 period_cnt;              //ms,运行时的计数器   流星
    unsigned char meteor_period; //周期值，单位秒   流星

    u8 static_mode_brightness;
    unsigned short led_num_max; //灯点数最大限制

#if WHITE_LIGHT_EX_ENABLE
    u8 ex_white_light_power;
    u8 ex_white_light_level;
#endif

} fc_effect_t;

#pragma pack()

extern fc_effect_t fc_effect;

void set_fc_effect(void);

void full_color_init(void);
void fc_led_num_fix(void);
void soft_turn_off_lights(void);   //软关灯处理
void soft_turn_on_the_light(void); //软开灯处理
void ls_set_speed(uint8_t s);
void ls_set_color(uint8_t n, uint32_t c);
void fc_static_effect(u8 n);
void ls_set_colors(uint8_t n, color_t *c);

void aws_rgb_mode_update(uint8_t power_sw_flag);

/************************************************** MT2110：段1 频谱/动画 *****************************************************/
/*
 * 2100 的"音乐模式"会把段1、段2 一起挂频谱；2110 把段1独立出来：默认七套配色方案
 * （索引 0~6），关闭 USER_SEG1_ANIM_ENABLE 时回退本文件旧 5 款，
 * 与段2 情景的 14 档互不影响。旧 5 款本体见 ws2812fx_effect.c 末尾的 mid_spectrum_effect()。
 */
#define MID_SPEC_STYLE_NUM   5   /* 旧回退款式数（USER_SEG1_ANIM_ENABLE=0 时使用） */
#define SEG1_ANIM_SCHEME_NUM 7   /* 七套纯色配色数 = 动画索引数量（顺序同七套配色表） */
#define MID_MUSIC_TIMEOUT_MS 500 /* 超过这个时间没有能量帧就整段全黑 */
#define MID_SPEC_ROTATE_MS                                                     \
    30000               /* 自动轮播间隔；到点后等段1全黑才真正切下一索引 */
#define MID_HOLD_MS 100 /* 没有新能量超过这个时间就开始回落（不再定格） */

/* 旧回退段1 的档位满格基准（新七配色不用本组宏，改用下面的 AGC 宏）：
   MID_GAIN_ADAPTIVE = 0  固定分档（默认），level 到 MID_SPEC_FULL_LEVEL 就满格
   MID_GAIN_ADAPTIVE = 1  自适应：按最近几秒的峰值归一，峰那一帧一定满格
   注意：自适应等于自动音量，小声也会满格；要"声音大灯才高"就保持 0 */
#define MID_GAIN_ADAPTIVE 0
#if MID_GAIN_ADAPTIVE
#define MID_SPEC_FULL_LEVEL 20  /* 自适应：峰值 = 满格 */
#define MID_ADC_FLOOR       200 /* 底噪门限，低于它按静音处理 */
#define MID_PEAK_DECAY      512 /* 峰值每 10ms 衰减 1/512，约 3.5s 半衰 */
#else
#define MID_SPEC_FULL_LEVEL 12 /* 旧回退：level 12~20 满格；新七配色不用（见 SEG1_ANIM_AGC_*） */
#endif

/* 新七配色段1 自己的能量自动增益（AGC）与平滑（旧 5 款回退、段2 仍用上面的旧档位和映射，不受影响）。
   依据 2026-12-19 实测日志：主机 0x04 约 80ms 一帧；固定映射会随音量按比例塌下去，故设备端按
   “近期有效能量参考 ref”归一：平时慢跟（约 2s），adc/ref 偏离 0.75~1.35 倍时快跟（约 0.3s）；
   目标按略上凸的二次曲线：target=min(1024, 160×ratio+240×ratio²)，ratio=adc/ref；ratio=1 时 400（≈39.1%，
   保持近期平均高度），ratio=1.5 时 780（≈76%），ratio≈1.76 时到 1024 满高——让强峰够得着 100%、
   又不把普通起伏整体抬高。强峰（目标≥75%）再用快升，普通目标仍慢升。
   adc<=SEG1_ANIM_ADC_GATE 视为无能量：不更新 ref、目标清 0，段1整段灭；连续无有效能量/停发约
   SEG1_ANIM_AGC_RESET_MS 后清 ref，下次有效帧按新参考重新起步。 */
#define SEG1_ANIM_ADC_GATE        16u   /* 原始能量底噪门限：adc<=此值按无能量（不驱动柱、不更新ref） */
#define SEG1_ANIM_AGC_LIN_COEF    160u  /* 目标曲线一次项：160×ratio（输出 Q10；ratio=1 时 160） */
#define SEG1_ANIM_AGC_QUAD_COEF   240u  /* 目标曲线二次项：240×ratio²；ratio=1 时合计 400≈39%，≈1.76 倍满高 */
#define SEG1_ANIM_AGC_SLOW_Q8     10u   /* 平时参考跟踪 Q8/80ms帧（约10/256，τ≈2.0s） */
#define SEG1_ANIM_AGC_FAST_Q8     60u   /* 大偏离时快跟 Q8/80ms帧（约60/256，τ≈0.3s） */
#define SEG1_ANIM_AGC_FAST_LO_Q8  192u  /* 快跟下限：adc/ref < 0.75 */
#define SEG1_ANIM_AGC_FAST_HI_Q8  346u  /* 快跟上限：adc/ref > 1.35 */
#define SEG1_ANIM_AGC_RESET_MS    500u  /* 连续无有效能量/停发这么久后清 AGC 参考，下次有效帧重新起算 */
#define SEG1_ANIM_ATTACK_STEP    128u   /* 普通目标上升：每 10ms 靠近 128/1024（约 12.5%），保持平滑 */
#define SEG1_ANIM_ATTACK_FAST_FROM 768u /* 强峰快升门槛：目标≥768/1024（75%）才启用 */
#define SEG1_ANIM_ATTACK_FAST_STEP 512u /* 强峰快升：每 10ms 靠近 512/1024（约 50%），约80ms一帧的峰值可冲到100% */
#define SEG1_ANIM_RELEASE_STEP   160u   /* 每 10ms 向目标回落 160/1024（约 15.6%），停音/降能更快收回 */
#define SEG1_ANIM_PEAK_DECAY_STEP 24u   /* 白峰每 10ms 回落 24/1024（原 9 太慢，随新回落一起加快） */

/* 旧回退频谱的柱高映射上限：须与板级 USER_WS2812_SEGMENT_1_LEN 一致；改段1 颗数时同步。
   段长决定“写多少颗”，这里决定“柱高映射到多少颗”，两者一致时整条段1都能涨柱。
   七配色频谱动画使用固定的 10 列映射（seg1_anim_col_h/base），不直接使用本宏。 */
#define MID_SPEC_BAR_LEN 80
/* 旧回退频谱专用：柱子至少这么高才画白色峰值点；新七配色白峰为独立单点，不受此阈值限制 */
#define MID_SPEC_PEAK_MIN_H 6

extern uint8_t mid_music_level;    /* 旧查表档位（0~20）；供旧回退、日志和熄灭判据，新七配色柱高不用它 */
extern uint16_t mid_music_idle_ms; /* 距上一帧能量信号的 10ms 计数 */
extern uint16_t mid_energy_adc;    /* 最近一帧原始能量（每帧含0）；新七配色段1 的 AGC/熄灭门限输入 */
extern uint16_t mid_energy_target_q10; /* 本帧有效能量经 AGC 算出的 Q10 目标（0~1024；无效帧=0） */
extern uint16_t mid_energy_agc_ref;    /* AGC 参考能量（近期有效 adc 的慢/快平均；0=尚未建立） */
extern uint16_t mid_energy_silent_ms;  /* 连续无有效能量的 10ms 计数（封顶 SEG1_ANIM_AGC_RESET_MS） */
extern uint8_t mid_spectrum_i;     /* 当前动画索引：按 SEG1_ANIM_SCHEME_NUM 循环，旧回退按 MID_SPEC_STYLE_NUM 循环 */
extern uint16_t mid_dbg_adc;  /* 最近一帧原始能量，仅调试打印用 */
extern uint16_t mid_peak_adc; /* 自适应满格基准（MID_GAIN_ADAPTIVE=1 时用） */

void mid_music_feed(uint8_t level); /* 收到能量帧时调用，刷新档位并清空闲计数 */
void mid_music_update(
    uint16_t adc); /* 能量帧（0x04）原始能量 → 0~20 档 → feed（led_strip_voice.c） */
void mid_music_tick(void);          /* 10ms 节拍里累加空闲时间 */
void mid_spectrum_style_next(void); /* 切下一索引（段1命令 0x05 0x09；7配色 / 旧回退5款） */
uint8_t mid_spectrum_get_style(void);
uint16_t mid_spectrum_effect(void); /* 段1 的效果函数本体 */
void mid_spectrum_attach(void); /* 把段1 挂成频谱（每次装配效果后调用） */

/**
 * @brief 七配色频谱动画是否整段熄灭
 * @return 1=已整段清0；0=有能量正在显示
 * @note 供 mid_music_tick() 的 30s 自动切换索引判断；仅 七配色频谱动画开关=1 时实现。
 */
uint8_t seg1_anim_is_dark(void);

/* 段1 单灯索引诊断模式（仅 USER_SEG1_ORDER_TEST_ENABLE=1 时编译，由 app_main 调用） */
void seg1_order_test_begin(void);
void seg1_order_test_tick(void);

/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/
void user_ex_white_light_set_power(uint8_t power);
void user_ex_white_light_switch_power(void);
void user_ex_white_light_set_level(uint32_t level);
uint8_t user_ex_white_light_get_power(void);
uint32_t user_ex_white_light_get_level(void);

void uart_update_current_white_light_level(uint8_t level);
void uart_update_current_white_light_power(uint8_t power);
/************************************************** 白光灯覆盖WS2812灯带 *****************************************************/

#endif
