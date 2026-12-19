#ifndef led_strip_voice_h
#define led_strip_voice_h

#include "led_strand_effect.h"

/* ============================================================================
 * 音乐频谱处理相关函数声明
 * ============================================================================ */

// 基础函数
/* 本地 ADC 麦克风路径当前未使用（声控改由主控能量帧驱动），声明与实现
 * 一起收起备用；恢复时同步取消本处及 led_strip_voice.c 对应 #if 0。 */
#if 0
int mic_adc_init(void);
u16 check_mic_adc(void);
#endif
u8 get_sound_result(void);
/* 旧流星触发读取接口当前无调用，声明与实现一起收起备用；恢复时同步取消
 * 本处及 led_strip_voice.c 对应 #if 0。 */
#if 0
u8 get_meteor_result(void);
#endif
uint8_t sound_handle(void);

// 新增高级频谱算法接口函数
#if USE_ADVANCED_SPECTRUM_ALGORITHM || defined(__cplusplus)
void spectrum_set_auto_gain(u8 enable);
void spectrum_set_noise_gate(u16 threshold);
void spectrum_get_status(u16 *current, u16 *filtered, u16 *display, u16 *peak);
void spectrum_reset(void);
#endif

// Audio Reactive Library 接口函数
#if USE_AUDIO_REACTIVE_LIB || defined(__cplusplus)
void ar_lib_set_sensitivity(u8 sensitivity);
void ar_lib_set_noise_gate(u8 threshold);
int ar_lib_get_status(char *stats_buffer, int buffer_size);
void ar_lib_reset(void);
void ar_lib_set_debug(u8 enabled);
#endif

#endif
