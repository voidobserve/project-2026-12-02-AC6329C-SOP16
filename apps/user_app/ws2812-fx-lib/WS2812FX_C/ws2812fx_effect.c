// 利用ws2812fx库，创建效果
#include "app_config.h"
#include "WS2812FX.h"
#include "ws2812fx_tool.h"
#include "Adafruit_NeoPixel.h"
#include "led_strand_effect.h"
#include "system/includes.h"

extern Segment *_seg;
extern uint16_t _seg_len;
extern Segment_runtime *_seg_rt;

/* 段内相对偏移安全写：off 相对 _seg->start，超出 [0, _seg_len) 直接丢弃。
   多段共用一条像素缓冲，效果里一律用相对偏移，避免写到相邻段或段外。 */
static void seg_set_pixel(uint16_t off, uint32_t c)
{
    if (off < _seg_len)
        WS2812FX_setPixelColor(_seg->start + off, c);
}

static void seg_set_pixel_rgbw(uint16_t off, uint8_t r, uint8_t g, uint8_t b,
                               uint8_t w)
{
    if (off < _seg_len)
        WS2812FX_setPixelColor_rgbw(_seg->start + off, r, g, b, w);
}

/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
void clean_step(void)
{

    _seg_rt->counter_mode_step = 0;
}

/* ****************项目专属效果******************************* */
// 调整RGB顺序效果，以红绿蓝跳变
uint16_t WS2812FX_adj_rgb_sequence(void)
{
    u32 c = BLUE;
    switch (_seg_rt->counter_mode_step) {
    case 0:
        c = RED;
        break;
    case 1:
        c = GREEN;
        break;
    case 2:
        c = BLUE;
        break;
    }

    Adafruit_NeoPixel_fill(c, _seg->start, _seg_len);

    if (_seg_rt->counter_mode_step < 3) {
        _seg_rt->counter_mode_step++;
    }
    return 1000;
}

// 亮度+最大提示效果
uint16_t max_bright_tips_blue(void)
{
    if (_seg_rt->counter_mode_step == 0) {
        Adafruit_NeoPixel_fill(BLUE, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step++;
    if (_seg_rt->counter_mode_step > 1) {
        extern void read_flash_device_status_init(void);
        read_flash_device_status_init();
        set_fc_effect();
    }
    return 100;
}

uint16_t max_bright_tips_puple(void)
{
    if (_seg_rt->counter_mode_step == 0) {
        Adafruit_NeoPixel_fill(PINK, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step++;
    if (_seg_rt->counter_mode_step > 1) {
        extern void read_flash_device_status_init(void);
        read_flash_device_status_init();
        set_fc_effect();
    }
    return 100;
}

uint16_t power_on_effect(void)
{
    if (_seg_rt->counter_mode_step) {
        Adafruit_NeoPixel_fill(WHITE, _seg->start, _seg_len);
    } else {
        Adafruit_NeoPixel_fill(GRAY, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step = !_seg_rt->counter_mode_step;
    _seg_rt->aux_param++;
    if (_seg_rt->aux_param > 6) {
        extern void read_flash_device_status_init(void);
        read_flash_device_status_init();
        set_fc_effect();
    }
    return (500);
}

uint16_t power_off_effect(void)
{
    if (_seg_rt->counter_mode_step) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    } else {
        Adafruit_NeoPixel_fill(RED, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step = !_seg_rt->counter_mode_step;
    _seg_rt->aux_param++;
    if (_seg_rt->aux_param > 4) {
        // 硬件关机
        // gpio_direction_output(IO_PORTA_08,0);
    }
    return (500);
}

// 解绑效果
uint16_t unbind_effect(void)
{
    if (_seg_rt->counter_mode_step) {
        Adafruit_NeoPixel_fill(WHITE, _seg->start, _seg_len);
    } else {
        Adafruit_NeoPixel_fill(GRAY, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step = !_seg_rt->counter_mode_step;

    return (500);
}
#endif

//**************************************************************************************************

/*
 * Color wipe function，多种颜色流水效果
 * LEDs are turned on (color1) in sequence, then turned off (color2) in sequence.
 * if (uint8_t rev == true) then LEDs are turned off in reverse order
 * 颜色擦除功能，用color1依次点亮LED,再用color2依次擦除
 * rev = 0:两个颜色同向， =1color2反方向擦除
 * IS_REVERSE:流水方向
 */
uint16_t WS2812FX_multiColor_wipe(uint8_t is_reverse, uint8_t rev)
{
    static uint32_t color[2];

    if (_seg_rt->counter_mode_step == _seg_len) {
        // 一个循环后更换颜色
        color[_seg_rt->aux_param] = _seg->colors[_seg_rt->aux_param3];
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= 2;
        _seg_rt->aux_param3++;
        _seg_rt->aux_param3 %= _seg->c_n;
    }
    if (_seg_rt->counter_mode_step == 0) {

        color[_seg_rt->aux_param] = _seg->colors[_seg_rt->aux_param3];
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= 2;
        _seg_rt->aux_param3++;
        _seg_rt->aux_param3 %= _seg->c_n;
        SET_CYCLE;
    }

    if (_seg_rt->counter_mode_step < _seg_len) {
        uint32_t led_offset = _seg_rt->counter_mode_step;
        if (is_reverse) {
            WS2812FX_setPixelColor(_seg->stop - led_offset, color[0]);
        } else {
            WS2812FX_setPixelColor(_seg->start + led_offset, color[0]);
        }
    } else {
        uint32_t led_offset = _seg_rt->counter_mode_step - _seg_len;
        if ((is_reverse && !rev) || (!is_reverse && rev)) {
            WS2812FX_setPixelColor(_seg->stop - led_offset, color[1]);
        } else {
            WS2812FX_setPixelColor(_seg->start + led_offset, color[1]);
        }
    }

    _seg_rt->counter_mode_step =
        (_seg_rt->counter_mode_step + 1) % (_seg_len * 2);

    return (_seg->speed);
}

// 多种颜色流水效果
// 正向流水，颜色同向
uint16_t WS2812FX_mode_multi_forward_same(void)
{
    return WS2812FX_multiColor_wipe(0, 0);
}

// 多种颜色流水效果
// 反向流水，颜色同向
uint16_t WS2812FX_mode_multi_back_same(void)
{
    return WS2812FX_multiColor_wipe(1, 0);
}

/*
在每一个LED颜色随机。并且淡出，淡入
Cycle a rainbow on each LED
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_fade_each_led(void)
{
    if (_seg_rt->counter_mode_step == 0) {
        _seg_rt->counter_mode_step = 0x0f;
        for (uint16_t i = _seg->start; i <= _seg->stop; i++) {
            WS2812FX_setPixelColor(i, WS2812FX_color_wheel(WS2812FX_random8()));
        }
    } else {
        WS2812FX_fade_out();
    }
    _seg_rt->counter_mode_step++;
    return (_seg->speed / 8);
}
#endif

// 功能：颜色块跳变效果，多个颜色块组成背景,以块为单位步进做流水,
// _seg->c_n:有效颜色数量
// SIZE_OPTION：决定颜色块大小
// IS_REVERSE:0 反向流水 ；1正向流水，WS2812FX_setOptions(REVERSE)来设置

/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_single_block_scan(void)
{
    uint8_t size = fc_effect.dream_scene.seg_size;
    uint8_t j;
    uint32_t c;

    if (size == 0) //段大小下发为 0 时内层 for 不执行，会让下面的 while 死循环
        size = 1;
    if (size > (_seg_len - 1))
        return 0;

    _seg_rt->counter_mode_step = 0;
    _seg_rt->aux_param = 0;
    while (_seg_rt->counter_mode_step < _seg_len) {
        for (j = 0; j < size; j++) {
            if (IS_REVERSE == 0) //反向流水
            {
                WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                                       _seg->colors[_seg_rt->aux_param]);
            } else {
                WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step,
                                       _seg->colors[_seg_rt->aux_param]);
            }
            _seg_rt->counter_mode_step++;
            if (_seg_rt->counter_mode_step >= _seg_len) {
                break;
            }
        }
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }

    c = _seg->colors[0];
    // 重新开始，对颜色转盘
    for (j = 1; j < _seg->c_n; j++) {
        // 把后面的颜色提前
        _seg->colors[j - 1] = _seg->colors[j];
    }
    _seg->colors[j - 1] = c;

    return _seg->speed * 5;
}
#endif

// 多段颜色同时流水效果
// SIZE_OPTION：像素点大小
// SIZE_SMALL   1
// SIZE_MEDIUM  3
// SIZE_LARGE   5
// SIZE_XLARGE  7

uint16_t WS2812FX_mode_multi_block_scan(void)
{
    uint8_t size = (SIZE_OPTION << 1) + 1;
    uint8_t j;
    uint16_t i;
    if (size > (_seg->stop - _seg->start))
        return 0;

    /* 构建背景颜色 */
    if (_seg_rt->counter_mode_step == 0) {
        while (_seg_rt->counter_mode_step < _seg_len) {
            for (j = 0; (j < size) && (_seg_rt->counter_mode_step < _seg_len);
                 j++) {
                WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                                       _seg->colors[_seg_rt->aux_param]);
                _seg_rt->counter_mode_step++;
            }
            _seg_rt->aux_param++;
            _seg_rt->aux_param %= _seg->c_n;
            // _seg_rt->aux_param %= MAX_NUM_COLORS;
        }
    } else {
        if (IS_REVERSE) //反向流水
        {
            WS2812FX_move_reverse(_seg->start, _seg->stop);
        } else {
            WS2812FX_move_forward(_seg->start, _seg->stop);
        }
    }

    return _seg->speed;
}

/*
 * Fades the LEDs between mutil colors
 */
#if 0
uint16_t WS2812FX_mode_mutil_fade(void)
{
  uint8_t size = 1 << SIZE_OPTION;
  uint16_t j;
  uint32_t color, color1,color0;
  int lum = _seg_rt->counter_mode_step;

  size = 5; //调试用
  _seg->c_n = 3; //调试用
  if(size > (_seg->stop - _seg->start))
    return 0;

  if(lum > 255) lum = 511 - lum; // lum = 0 -> 255 -> 0
  _seg_rt->aux_param = 0;
  _seg_rt->aux_param2_ex = 0;
  // if(_seg_rt->aux_param2_ex == 0)
  {
    while(_seg_rt->aux_param2_ex  < _seg->stop)
    {
      color0 = _seg->colors[_seg_rt->aux_param];
      _seg_rt->aux_param++;
      _seg_rt->aux_param %= _seg->c_n;
      color1 = _seg->colors[_seg_rt->aux_param];
      _seg_rt->aux_param++;
      _seg_rt->aux_param %= _seg->c_n;
      color = WS2812FX_color_blend(color1, color0, lum);
      for(j = 0; j < size; j++)
      {
        WS2812FX_setPixelColor( _seg->start + _seg_rt->aux_param2_ex, \
                                color);
        _seg_rt->aux_param2_ex++;
        if(_seg_rt->aux_param2_ex  > _seg->stop)
        {
          break;
        }
      }
    }
  }




  // uint32_t color = WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);
  // Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

  // 此时颜色停留在color1,把color0颜色变换
  if(_seg_rt->counter_mode_step==0)
  {

  }

  _seg_rt->counter_mode_step++;

  // 此时颜色停留在color1
  if(_seg_rt->counter_mode_step > 511) {
    _seg_rt->counter_mode_step = 0;
    SET_CYCLE;
  }
  // 此时颜色停留再color0
  if(_seg_rt->counter_mode_step == 256)
  {

  }
  return (_seg->speed / 32);
}

#endif

// 多段颜色，同时在做渐变效果，每段效果把_seg->colors轮转
// SIZE_OPTION：像素点大小
// SIZE_SMALL   1
// SIZE_MEDIUM  3
// SIZE_LARGE   5
// SIZE_XLARGE  7
// WS2812FX_set_coloQty()设置颜色数量
uint16_t WS2812FX_mode_mutil_fade(void)
{
    uint8_t size = fc_effect.dream_scene.seg_size;
    uint16_t j;
    uint8_t cnt0 = 0, cnt1 = 1;
    uint32_t color, color1, color0;
    static uint32_t c1[MAX_NUM_COLORS];
    int lum = _seg_rt->counter_mode_step;

    if (size > (_seg->stop - _seg->start) && size == 0)
        return 0;
    if (size == 0) //段大小下发为 0 时内层 for 不执行，会让下面的 while 死循环
        size = 1;

    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0
    _seg_rt->aux_param = 0;
    _seg_rt->aux_param2_ex = 0;

    if (_seg_rt->aux_param3 == 0) {
        _seg_rt->aux_param3 = 1;
        memcpy(c1, _seg->colors, MAX_NUM_COLORS * 4);
    }

    while (_seg_rt->aux_param2_ex < _seg_len) {
        color0 = _seg->colors[cnt0];
        cnt0++;
        cnt0 %= _seg->c_n;
        color1 = c1[cnt1];
        cnt1++;
        cnt1 %= _seg->c_n;
        color = WS2812FX_color_blend(color1, color0, lum);
        for (j = 0; j < size; j++) {
            WS2812FX_setPixelColor(_seg->start + _seg_rt->aux_param2_ex, color);
            _seg_rt->aux_param2_ex++;
            if (_seg_rt->aux_param2_ex >= _seg_len) {
                break;
            }
        }
    }

    _seg_rt->counter_mode_step += 4;

    // 此时颜色停留在color1
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;
        // color0的颜色池左移1

        SET_CYCLE;
    }

    // 此时颜色停留在color1,把color0颜色变换,color0向左转盘
    if (_seg_rt->counter_mode_step == 0) {
        uint32_t c_tmp;
        c_tmp = _seg->colors[0];

        memmove(_seg->colors, _seg->colors + 1, (_seg->c_n - 1) * 4);

        _seg->colors[_seg->c_n - 1] = c_tmp;
    }

    // 此时颜色停留再color0
    if (_seg_rt->counter_mode_step == 256) {
        // color1的颜色池左移1
        uint32_t c_tmp;
        c_tmp = c1[0];
        memmove(&c1[0], &c1[1], (_seg->c_n - 1) * 4);

        c1[_seg->c_n - 1] = c_tmp;
    }
    return (_seg->speed / 32);
}

// 多段颜色构成背景色，做呼吸效果
// SIZE_OPTION：像素点大小
// SIZE_SMALL   1
// SIZE_MEDIUM  3
// SIZE_LARGE   5
// SIZE_XLARGE  7
// WS2812FX_set_coloQty()设置颜色数量

uint16_t WS2812FX_mode_mutil_breath(void)
{
    uint8_t size = fc_effect.dream_scene.seg_size;
    uint8_t j;
    uint16_t lum = _seg_rt->aux_param3;
    uint32_t color;

    if (lum > 255) {
        lum = 511 - lum;
    }
    if (size > (_seg->stop - _seg->start))
        return 0;
    if (size == 0) //段大小下发为 0 时内层 for 不执行，会让下面的 while 死循环
        size = 1;
    _seg_rt->counter_mode_step = 0;
    _seg_rt->aux_param = 0;
    while (_seg_rt->counter_mode_step < _seg_len) {
        for (j = 0; (j < size) && (_seg_rt->counter_mode_step < _seg_len);
             j++) {
            color =
                WS2812FX_color_blend(0, _seg->colors[_seg_rt->aux_param], lum);
            WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                                   color);
            _seg_rt->counter_mode_step++;
        }
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }

    _seg_rt->aux_param3 += 2;
    if (_seg_rt->aux_param3 > (512 - 5)) {
        _seg_rt->aux_param3 = 5;
    }

    return _seg->speed;
}

// 多段颜色构成背景色，做闪烁
// SIZE_OPTION：像素点大小
// SIZE_SMALL   1
// SIZE_MEDIUM  3
// SIZE_LARGE   5
// SIZE_XLARGE  7
// WS2812FX_set_coloQty()设置颜色数量

uint16_t WS2812FX_mode_mutil_twihkle(void)
{
    uint8_t size = (SIZE_OPTION << 1) + 1;
    uint8_t j;
    // size = 5;
    // _seg->c_n = 3;
    if (size > (_seg->stop - _seg->start))
        return 0;

    _seg_rt->counter_mode_step = 0;
    _seg_rt->aux_param = 0;
    if (_seg_rt->aux_param3) {
        while (_seg_rt->counter_mode_step < _seg_len) {
            for (j = 0; (j < size) && (_seg_rt->counter_mode_step < _seg_len);
                 j++) {
                WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                                       _seg->colors[_seg_rt->aux_param]);
                _seg_rt->counter_mode_step++;
            }
            _seg_rt->aux_param++;
            _seg_rt->aux_param %= _seg->c_n;
        }
    } else {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    }

    _seg_rt->aux_param3 = !_seg_rt->aux_param3;

    return _seg->speed;
}

// 多种颜色跳变
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mutil_c_jump(void)
{

    Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->counter_mode_step],
                           _seg->start, _seg_len);
    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg->c_n;

    return _seg->speed;
}
#endif

extern void aws_pixels_dynamic_mode_change(u8 dir);
uint8_t poweron_anim_finished = 0;

uint16_t led_poweron_jump(void)
{
    //   printf("led_poweron_jump step = %d, %08X",_seg_rt->counter_mode_step, _seg->colors[_seg_rt->counter_mode_step]);

    if (_seg_rt->counter_mode_step >= 3) {
        poweron_anim_finished = 1;
        // aws_pixels_dynamic_mode_change(CHANGE_DIR_STAND);
        // aws_pixels_static_mode_change(CHANGE_DIR_STAND);
        return 1000;
    }
    Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->counter_mode_step % _seg->c_n],
                           _seg->start, _seg_len);
    _seg_rt->counter_mode_step++;
    //   _seg_rt->counter_mode_step %= _seg->c_n;

    return 300;
}

uint16_t led_poweron_jump2(void)
{
    //   printf("led_poweron_jump2 step = %d, %08X",_seg_rt->counter_mode_step, _seg->colors[_seg_rt->counter_mode_step]);

    if (_seg_rt->counter_mode_step >= 3) {
        poweron_anim_finished = 1;
        // aws_pixels_dynamic_mode_change(CHANGE_DIR_STAND);
        // aws_pixels_static_mode_change(CHANGE_DIR_STAND);
        return 1000;
    }

    Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->counter_mode_step % _seg->c_n],
                           _seg->start, _seg_len);
    //   if( _seg_rt->counter_mode_step < 2)
    //     _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step++;
    // _seg_rt->counter_mode_step %= _seg->c_n;

    return 300;
}

uint16_t led_scene_multi_color_jump(void)
{

    Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->counter_mode_step],
                           _seg->start, _seg_len);
    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg->c_n;

    return _seg->speed;
}

u8 si = 0;
uint16_t rgbw_mutil_c_jump(void)
{
    u32 color;
    // if(_seg_rt->rgbw_counter_mode_step == 0)
    // {
    // color = RED;
    // }
    // else if(_seg_rt->rgbw_counter_mode_step == 1)
    // {
    //   color = GREEN;
    // }
    // else if(_seg_rt->rgbw_counter_mode_step == 1)
    // {
    //   color = BLUE;
    // }
    color = _seg->colors[si];
    // printf("_seg_rt->counter_mode_step=%d",si);
    // printf("color=%04x",color);

    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    // _seg_rt->rgbw_counter_mode_step++;
    // _seg_rt->rgbw_counter_mode_step %= _seg->c_n;
    si++;
    si %= _seg->c_n;
    return _seg->speed;
}

// 支持多颜色频闪
uint16_t WS2812FX_mutil_strobe(void)
{
    if (_seg_rt->aux_param == 0) {
        Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->counter_mode_step],
                               _seg->start, _seg_len);
        _seg_rt->counter_mode_step++;
        _seg_rt->counter_mode_step %= _seg->c_n;
    } else {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    }
    _seg_rt->aux_param = !_seg_rt->aux_param;

    return _seg->speed;
}

// 整条灯带渐变，支持多种颜色之间切换
// 颜色池：fc_effect.dream_scene.rgb[]
// 颜色数量fc_effect.dream_scene.c_n
uint16_t WS2812FX_mutil_c_gradual(void)
{
    static u8 index;
    u32 rgb;
    static u8 pp = 0;

    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0

    // _seg->colors[1]:目标颜色
    uint32_t color =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);

    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    if (_seg_rt->counter_mode_step == 256) {
        pp = 2;
        index++;
        index %= fc_effect.dream_scene.c_n;

        rgb = ((u32)fc_effect.dream_scene.rgb[index].r << 16) |
              ((u32)fc_effect.dream_scene.rgb[index].g << 8) |
              ((u32)fc_effect.dream_scene.rgb[index].b);

        _seg->colors[0] = color;
        _seg->colors[1] = rgb;
    }

    _seg_rt->counter_mode_step++;
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;

        // SET_CYCLE;
    }
    return (_seg->speed / 5);
}

uint16_t WS2812FX_mutil_c_gradual2(void)
{
    static u8 index2;
    u32 rgb2;

    int lum2 = _seg_rt->rgbw_counter_mode_step;
    if (lum2 > 255)
        lum2 = 511 - lum2; // lum = 0 -> 255 -> 0

    // _seg->colors[1]:目标颜色
    uint32_t color2 =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum2);

    Adafruit_NeoPixel_fill(color2, _seg->start, _seg_len);

    if (_seg_rt->rgbw_counter_mode_step == 256) {

        index2++;
        index2 %= fc_effect.dream_scene.c_n;

        rgb2 = ((u32)fc_effect.dream_scene.rgb[index2].r << 16) |
               ((u32)fc_effect.dream_scene.rgb[index2].g << 8) |
               ((u32)fc_effect.dream_scene.rgb[index2].b);

        _seg->colors[0] = color2;
        _seg->colors[1] = rgb2;
    }

    _seg_rt->rgbw_counter_mode_step++;
    if (_seg_rt->rgbw_counter_mode_step > 511) {
        _seg_rt->rgbw_counter_mode_step = 0;

        // SET_CYCLE;
    }
    return (_seg->speed / 5);
}

uint16_t rgbw_mutil_c_gradual(void)
{
    static u8 index;
    u32 rgb;
    static u8 pp = 0;

    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0

    // _seg->colors[1]:目标颜色
    uint32_t color =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);

    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    if (_seg_rt->counter_mode_step == 256) {
        pp = 2;
        index++;
        index %= fc_effect.rgbw_scene.c_n;

        rgb = ((u32)fc_effect.rgbw_scene.rgb[index].r << 16) |
              ((u32)fc_effect.rgbw_scene.rgb[index].g << 8) |
              ((u32)fc_effect.rgbw_scene.rgb[index].b);

        _seg->colors[0] = color;
        _seg->colors[1] = rgb;
    }

    _seg_rt->counter_mode_step += 2;
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;

        SET_CYCLE;
    }
    return (_seg->speed / 5);
}

// // 整条灯带呼吸，每次呼吸切换颜色
// uint16_t mutil_c_breath(void)
// {
//   int lum = _seg_rt->counter_mode_step;
//   if(lum > 255) lum = 511 - lum; // lum = 0 -> 255 -> 0

//   uint32_t color =  WS2812FX_color_blend(0,_seg->colors[_seg_rt->aux_param], lum);
//   Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

//   _seg_rt->counter_mode_step += 1;
//   if(_seg_rt->counter_mode_step > 511) {
//     _seg_rt->counter_mode_step = 0;
//     _seg_rt->aux_param++;
//     _seg_rt->aux_param %= _seg->c_n;
//     printf("\n _seg_rt->aux_param=%d",_seg_rt->aux_param);
//     printf("\n c=%x",_seg->colors[_seg_rt->aux_param]);
//     return 3000 + _seg->speed;
//   }
//   else if(_seg_rt->counter_mode_step == 255)
//   {
//     return _seg->speed;
//   }

//   else{
//     return 20;
//   }
// }

//森木光纤灯
// rgb通道呼吸
// 按照用户需求，亮5秒，灭3秒。这个时间为最小时间单位，进行调节
// 整体呼吸，亮-》灭-》亮
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t breath_rgb(void)
{

    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0

    uint32_t color =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    _seg_rt->counter_mode_step += 1;
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;

        return 3000 + _seg->speed;
    } else if (_seg_rt->counter_mode_step == 255) {
        return _seg->speed;
    }

    else {
        return 20;
    }
}
#endif

//-------------------------------------- 声控-----------------------------------------
// ----------------------------------------------------------------------------全彩音乐效果
typedef enum
{
    E_RISE,
    E_TOP
} FS_ACT;

typedef struct
{
    uint8_t act; //当前动作，0：上升：1：顶部效果
    uint16_t c_pos;
    uint16_t c_pos1;
    uint16_t trg;
} music_oc_t; //oc:open/close 开合模式

music_oc_t m_oc = {.trg = 15};
music_oc_t m_oc2 = {.trg = 15};
typedef struct
{
    uint8_t act;       //当前动作，0：上升：1：顶部效果
    uint16_t rise_tag; //上升的目标值
    uint16_t c_pos;    //当前位置
    uint8_t fall_sp;   //下降速度
    short int top_pos;
    uint8_t top_sp; //顶端速度
    uint32_t bgc;   //背景颜色
} music_fs_t;       //频谱声控

music_fs_t m_fs = {
    // .rise_tag = 40,
    .rise_tag = 0,
    .bgc = GRAY,
    .act = E_TOP,
};
music_fs_t m_fs2 = {
    // .rise_tag = 40,
    .rise_tag = 0,
    .bgc = GRAY,
    .act = E_TOP,
};
// p:百分比
void set_music_oc_trg(u8 p) //修改灯带上升的长度
{
    // m_oc.trg = p + 1;    //16个灯 9时就爆灯
    // m_oc2.trg = p * 4;   //16个灯 9时就爆灯
    m_oc.trg = p * USER_WS2812_SEGMENT_1_LEN / 19 + 1;
    m_oc2.trg = p * 4 * USER_WS2812_SEGMENT_2_LEN / 60;
}
// p:百分比
void set_music_fs_trg(u8 p)
{
    // m_fs.rise_tag = p;   // 100
    // m_fs2.rise_tag = p*4-3;   // 100  *4是因为原来的15，另外一个是60，是15的4倍
    m_fs.rise_tag = p * USER_WS2812_SEGMENT_1_LEN / 19;
    /* p=0 时 (p*4-3) 会按无符号下溢成 65532，被 music_fs_green_blue2() 夹成满段；
       这里先算有符号值并钳到 0，避免低能量时两侧瞬间长满。 */
    {
        int v = (int)p * 4 - 3;
        if (v < 0)
            v = 0;
        m_fs2.rise_tag = (uint16_t)(v * USER_WS2812_SEGMENT_2_LEN / 60);
    }
}

//------------------------------------------七彩声控效果
extern u8 get_sound_result(void);
// 渐变，触发变色
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t fc_music_gradual(void)
{

    uint32_t color = WS2812FX_color_wheel(_seg_rt->counter_mode_step);

    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    if (get_sound_result()) {
        _seg_rt->counter_mode_step += 20;
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;

    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    return (100);
}

// 呼吸，触发渐亮-》渐暗，最后黑，每次变色
uint16_t fc_music_breath(void)
{
    static uint32_t color1;
    if (get_sound_result()) {
        // if(_seg_rt->counter_mode_step == 0)
        {
            color1 = WS2812FX_color_wheel(_seg_rt->aux_param);
            _seg_rt->aux_param += 5;
        }
        _seg_rt->counter_mode_step = 1;
    }

    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0

    uint32_t color = WS2812FX_color_blend(0, color1, lum);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);
    if (_seg_rt->counter_mode_step != 0) {
        _seg_rt->counter_mode_step += 8;
    }
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;
    }
    return 10;
}

// 定色，触发换颜色
uint16_t fc_music_static(void)
{
    uint32_t color1;
    if (get_sound_result()) {
        // if(_seg_rt->counter_mode_step == 0)
        {
            color1 = WS2812FX_color_wheel(_seg_rt->aux_param);
            _seg_rt->aux_param += 20;
        }
        Adafruit_NeoPixel_fill(color1, _seg->start, _seg_len);
    }

    return 0xffff;
}

// 定色，触发黑->爆闪一下，每次变色
uint16_t fc_music_twinkle(void)
{
    uint32_t color1;
    if (get_sound_result()) {
        // if(_seg_rt->counter_mode_step == 0)
        {
            color1 = WS2812FX_color_wheel(_seg_rt->aux_param);
            _seg_rt->aux_param += 20;
        }
        Adafruit_NeoPixel_fill(color1, _seg->start, _seg_len);
    } else {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    }
    return 100;
}
#endif

//----------------------------------------------------------end

extern u16 get_max_sp(void);
#define MAX_RATE 17
uint8_t met_trg = 0;
// 流星发射，声音触发，可以连续发射
uint16_t music_meteor(void)
{

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[MAX_RATE] = {100, 75, 45, 30, 20, 15, 10, 7, 5,
                                    3,   2,  0,  0,  0,  0,  0,  0};
    int w = (_seg->colors[0] >> 24) & 0xff;
    int r = (_seg->colors[0] >> 16) & 0xff;
    int g = (_seg->colors[0] >> 8) & 0xff;
    int b = _seg->colors[0] & 0xff;
    if (met_trg) {
        _seg->colors[0] = WS2812FX_color_wheel(_seg_rt->counter_mode_step);
        _seg_rt->counter_mode_step = _seg_rt->counter_mode_step + 33 & 0xff;
        if (i == MAX_RATE - 1) {
            i = 0;
        }
        met_trg = 0;
    }

    WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;
    WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);

    if (i < MAX_RATE - 1)
        i++;

    return (30);
}

// 彩虹色滚动，音乐触发加速
uint16_t trg_en, sp_en = 10, en_cnt;

uint16_t music_energy(void)
{

    //   for(uint16_t i=0; i < _seg_len; i++) {
    //     uint32_t color = WS2812FX_color_wheel(((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
    //     WS2812FX_setPixelColor(_seg->stop - i, color);
    //     // r = (color >> 16) & 0xFF * index / 100;
    //     // g = (color >>  8) & 0xFF * index / 100;
    //     // b =  color        & 0xFF * index / 100;
    //     // WS2812FX_setPixelColor_rgb(_seg->stop - i, r, g, b);
    //   }

    // if(trg_en)
    // {
    //   sp_en = get_max_sp();
    //   en_cnt++;
    //   _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 20) & 0xFF;
    //   if(en_cnt>10)
    //   {
    //     trg_en = 0;
    //   }
    // }
    // else{
    //   en_cnt = 0;
    //   sp_en = 30;
    //   _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    // }

    return (sp_en);
}

/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t music_star_sp;
// 采集声音的ADC值
void set_mss(uint16_t s)
{
    if (500 > s)
        music_star_sp = 500 - s;
    else
        music_star_sp = 10;
    if (music_star_sp < 10)
        music_star_sp = 10;
}
#endif
uint8_t music_s_m; //0:随机颜色；1：白色，2：蓝色
void set_music_s_m(u8 m)
{
    music_s_m = m;
}

// 星空效果，音乐触发，更多星星，闪烁速度更快
uint16_t music_star(void)
{
    uint8_t j = 2;
    if (music_s_m == 0)
        _seg->colors[0] = WS2812FX_color_wheel(WS2812FX_random8());
    if (music_s_m == 1)
        _seg->colors[0] = WHITE;
    if (music_s_m == 2)
        _seg->colors[0] = BLUE;
    uint8_t w = (_seg->colors[0] >> 24) & 0xFF;
    uint8_t r = (_seg->colors[0] >> 16) & 0xFF;
    uint8_t g = (_seg->colors[0] >> 8) & 0xFF;
    uint8_t b = (_seg->colors[0] & 0xFF);
    uint8_t lum = max(w, max(r, max(g, b))) / 2;

    if (trg_en) {
        sp_en = get_max_sp();
        _seg_rt->aux_param++;
        if (_seg_rt->aux_param > 3) //加速持续时间
        {
            _seg_rt->aux_param = 0;
            trg_en = 0;
        }

    } else {
        sp_en = 500;
    }

    en_cnt += 10;
    if (en_cnt >= sp_en)
    // if(en_cnt >= music_star_sp)
    {
        en_cnt = 0;
        WS2812FX_fade_out();
        for (uint16_t i = 0; i <= j; i++) {
            int flicker = WS2812FX_random8_lim(lum);

            WS2812FX_setPixelColor_rgbw(
                _seg->start + WS2812FX_random16_lim(_seg_len),
                max(r - flicker, 0), max(g - flicker, 0), max(b - flicker, 0),
                max(w - flicker, 0));
        }
    }
    SET_CYCLE;
    return (10);
}

// 彩虹闪烁，有声音两彩虹，没声音灭
uint16_t music_rainbow_flash(void)
{
    uint16_t i;

    if (trg_en) {
        en_cnt++;
        if (en_cnt > 10) {
            trg_en = 0;
        }
    } else {
        en_cnt = 0;
        Adafruit_NeoPixel_fill(GRAY, _seg->start, _seg_len);
    }

    if (trg_en) {
        for (i = 0; i < _seg_len; i++) {
            uint32_t color = WS2812FX_color_wheel(
                ((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
            WS2812FX_setPixelColor(_seg->start + i, color);
        }
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 2) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    return (get_max_sp());
}

uint16_t music_multi_c_flow(void)
{
    uint8_t size = 5;
    uint8_t j, reverse;
    uint16_t i;

    if (trg_en) {
        // trg_en = 0;
        // if(sp_en >10)
        //   sp_en -= 10;
        // else sp_en = 10;
        sp_en = 10;
        _seg_rt->aux_param++;
        if (_seg_rt->aux_param > 3) //加速持续时间
        {
            _seg_rt->aux_param = 0;
            trg_en = 0;
        }

    } else {
        sp_en = 500;
        // if(sp_en<500)
        //   sp_en +=10;
        // else sp_en = 500;
    }

    en_cnt += 10;
    // printf("%d",music_star_sp);
    // if(music_star_sp < 80)
    // {
    //   music_star_sp = music_star_sp/3;
    // }
    // else  if(music_star_sp < 100)
    // {
    //   music_star_sp = music_star_sp/2;
    // }
    // else if(music_star_sp < 150)
    // {
    //   music_star_sp = music_star_sp*3;
    // }
    // else if(music_star_sp < 200)
    // {
    //   music_star_sp = music_star_sp*4;
    // }
    // else
    // {
    //   music_star_sp = music_star_sp*5;

    // }

    if (en_cnt >= sp_en) {
        en_cnt = 0;
        /* 构建背景颜色 */
        if (_seg_rt->counter_mode_step == 0) {
            while (_seg_rt->counter_mode_step < _seg_len) {
                _seg->colors[0] = WS2812FX_color_wheel(
                    WS2812FX_get_random_wheel_index(WS2812FX_random8()));
                for (j = 0;
                     (j < size) && (_seg_rt->counter_mode_step < _seg_len);
                     j++) {
                    WS2812FX_setPixelColor(_seg->start +
                                               _seg_rt->counter_mode_step,
                                           _seg->colors[0]);
                    _seg_rt->counter_mode_step++;
                }
            }
        } else {

            if (reverse) //反向流水
            {
                WS2812FX_move_reverse(_seg->start, _seg->stop);
            } else {
                WS2812FX_move_forward(_seg->start, _seg->stop);
            }
        }
    }

    return 10;
}

// oc:open clos,开合模式
uint16_t music_oc_2(void)
{
    uint8_t i, j;
    if (m_oc.trg > _seg_len / 2) {
        m_oc.trg = _seg_len / 2;
    }

    if (_seg_rt->aux_param == 0) {
        m_oc.c_pos = _seg_len / 2;
        m_oc.c_pos1 = _seg_len / 2;
        _seg_rt->aux_param = 1;
    }

    for (i = _seg_len / 2; i < m_oc.c_pos; i++) {
        uint32_t color = WS2812FX_color_wheel(
            ((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
        seg_set_pixel((uint16_t)i, color); //段内相对偏移，中间向两端张开
        seg_set_pixel((uint16_t)(_seg_len - i - 1), color);
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    if (m_oc.act == E_RISE) {
        if (m_oc.c_pos < _seg_len / 2 + m_oc.trg) {
            m_oc.c_pos++;
        } else {
            m_oc.act = E_TOP;
            m_oc.trg = 0;
        }

        if (m_oc.c_pos1 > _seg_len / 2 - m_oc.trg && m_oc.c_pos1 > 0) {
            m_oc.c_pos1--;
        }
    } else {
        seg_set_pixel((uint16_t)m_oc.c_pos, 0);
        seg_set_pixel((uint16_t)m_oc.c_pos1, 0);

        if (m_oc.c_pos > _seg_len / 2) {
            m_oc.c_pos--;
        }
        if (m_oc.c_pos1 < _seg_len / 2) {
            m_oc.c_pos1++;
        }
    }

    if (m_oc.c_pos < _seg_len / 2 + m_oc.trg) {
        m_oc.act = E_RISE;
    }

    return (get_max_sp());
}

// 两边往中间跑，开合效果
uint16_t music_2_side_oc(void)
{
    uint32_t color;
    // 顺序上升是：从1 ~ 一半
    // 倒序上升是：最长 ~ 一半
    uint8_t i, j;

    if (m_oc.trg > _seg_len / 2 + 1) //+1：两端合拢到最中间那颗时整段才算铺满
    {
        m_oc.trg = _seg_len / 2 + 1;
    }
    /* 设置初值 */
    if (_seg_rt->aux_param == 0) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
        m_oc.c_pos = 1;         //顺序的位置，从0开始
        m_oc.c_pos1 = _seg_len; //倒叙的位置，从最后一点开始
        _seg_rt->aux_param = 1;
    }

    //  printf("\n m_oc.trg=%d",m_oc.trg);
    // printf("m_oc.c_pos = %d", m_oc.c_pos);
    // printf("m_oc.c_pos1 = %d", m_oc.c_pos1);

    //填颜色
    for (i = 1; i < m_oc.c_pos; i++) {
        // uint32_t color = WS2812FX_color_wheel(((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);

        if (i < (3 * USER_WS2812_SEGMENT_1_LEN / 19)) {
            color = BLUE;

        } else if (i >= (3 * USER_WS2812_SEGMENT_1_LEN / 19) &&
                   i < (7 * USER_WS2812_SEGMENT_1_LEN / 19)) {
            color = GREEN;
        } else {
            color = RED;
        }

        seg_set_pixel((uint16_t)(i - 1), color);        //段首 -> 中间
        seg_set_pixel((uint16_t)(_seg_len - i), color); //段尾 -> 中间
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    /* 上升处理 */
    if (m_oc.act == E_RISE) {
        if (m_oc.c_pos <
            m_oc.trg) //顺序上升位置，堆积上升   可以控制两端是否连接
        {
            m_oc.c_pos++;
        } else {
            m_oc.act = E_TOP; //标记来到顶端
            m_oc.trg = 0;     //清除触发长度，为下降准备
        }

        if (m_oc.c_pos1 > _seg_len - m_oc.trg &&
            m_oc.c_pos1 > 0) //倒序上升位置，
        {
            m_oc.c_pos1--;
        }
    }
    /* 下降处理 */
    else {
        seg_set_pixel((uint16_t)(m_oc.c_pos - 1), 0);
        seg_set_pixel((uint16_t)(m_oc.c_pos1 - 1), 0);

        if (m_oc.c_pos > 1) //计算顺序下降位置
        {
            m_oc.c_pos--;
        }
        if (m_oc.c_pos1 < _seg_len) {
            m_oc.c_pos1++;
        }
    }

    if (m_oc.c_pos < m_oc.trg) {
        m_oc.act = E_RISE;
    }
    // return (get_max_sp());
    return (10); //该速度应与acd值的获取时间一样
}

// 两边往中间跑，开合效果
uint16_t music_2_side_oc2(void)
{

#if 1
    uint32_t color;
    // 顺序上升是：从1 ~ 一半
    // 倒序上升是：最长 ~ 一半
    uint8_t i, j;

    if (m_oc2.trg > _seg_len / 2 + 1) //+1：两端合拢到最中间那颗时整段才算铺满
    {
        m_oc2.trg = _seg_len / 2 + 1;
    }
    /* 设置初值 */
    if (_seg_rt->aux_param == 0) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
        m_oc2.c_pos = 1;         //顺序的位置，从0开始
        m_oc2.c_pos1 = _seg_len; //倒叙的位置，从最后一点开始
        _seg_rt->aux_param = 1;
    }

    //填颜色
    for (i = 1; i < m_oc2.c_pos; i++) {

        if (i < (6 * USER_WS2812_SEGMENT_2_LEN / 60)) {
            color = BLUE;

        } else if (i >= (6 * USER_WS2812_SEGMENT_2_LEN / 60) &&
                   i < (24 * USER_WS2812_SEGMENT_2_LEN / 60)) {
            color = GREEN;
        } else {
            color = RED;
        }

        //段内相对偏移，两段都适用
        seg_set_pixel((uint16_t)(i - 1), color);        //段首 -> 中间
        seg_set_pixel((uint16_t)(_seg_len - i), color); //段尾 -> 中间
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    /* 上升处理 */
    if (m_oc2.act == E_RISE) {
        if (m_oc2.c_pos <
            m_oc2.trg) //顺序上升位置，堆积上升   可以控制两端是否连接
        {
            m_oc2.c_pos += 1;
        } else {
            m_oc2.act = E_TOP; //标记来到顶端
            m_oc2.trg = 0;     //清除触发长度，为下降准备
        }

        if (m_oc2.c_pos1 > _seg_len - m_oc2.trg &&
            m_oc2.c_pos1 > 0) //倒序上升位置，
        {
            m_oc2.c_pos1 -= 1;
        }
    }
    /* 下降处理 */
    else {
        seg_set_pixel((uint16_t)(m_oc2.c_pos - 1), 0);
        seg_set_pixel((uint16_t)(m_oc2.c_pos1 - 1), 0);

        if (m_oc2.c_pos > 1) //计算顺序下降位置
        {
            m_oc2.c_pos--;
        }
        if (m_oc2.c_pos1 < _seg_len) {
            m_oc2.c_pos1++;
        }
    }

    if (m_oc2.c_pos < m_oc2.trg) {
        m_oc2.act = E_RISE;
    }
#endif
    return (10); //该速度应与acd值的获取时间一样
}

uint16_t sp;

// 频谱，生长效果，到达最高位置，顶点变成白色，慢慢下降
uint16_t music_fs(void)
{
    uint8_t i;
    uint32_t color_top, color;
    if (m_fs.rise_tag > _seg_len)
        m_fs.rise_tag = _seg_len;

    for (i = 0; i < m_fs.c_pos; i++) //上升点亮灯带
    {
        color = WS2812FX_color_wheel(
            ((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
        seg_set_pixel((uint16_t)i, color);
        // if(m_fs.top_pos<i)    //点亮顶端白点
        // WS2812FX_setPixelColor( i+1, WHITE);
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    if (m_fs.act == E_RISE) {
        if (m_fs.c_pos < m_fs.rise_tag - 1) //-1是留一个点位置给顶端显示白点
        {
            m_fs.c_pos++;

        } else //到达顶端
        {
            m_fs.act = E_TOP;
            if (m_fs.c_pos > m_fs.top_pos) //刷新顶端值
            {
                m_fs.top_pos = m_fs.c_pos;
                color_top = color;
            }
            m_fs.rise_tag = 0;
        }
        // voice_c%=voice_trg;

    } else {
        if (m_fs.fall_sp >= 3) {
            m_fs.fall_sp = 0;
            if (m_fs.c_pos > 0)
                m_fs.c_pos--;
            seg_set_pixel((uint16_t)m_fs.c_pos, 0);
        }
        m_fs.fall_sp++;
    }

    if (m_fs.rise_tag >= m_fs.c_pos && m_fs.rise_tag > 0) {
        m_fs.act = E_RISE;
    } else {
        m_fs.act = E_TOP;
    }

    if (m_fs.top_pos >= m_fs.c_pos) {
        if (m_fs.top_sp >= 10) {
            seg_set_pixel((uint16_t)(m_fs.top_pos + 2), BLACK);
            seg_set_pixel((uint16_t)(m_fs.top_pos + 1), color_top);
            seg_set_pixel((uint16_t)m_fs.top_pos, color_top);
            m_fs.top_sp = 0;
            m_fs.top_pos--;
        }
        m_fs.top_sp++;
    }

    return (get_max_sp());
}

// 频谱，生长效果，背景色可调
uint16_t music_fs_bc(void)
{
    uint16_t i;
    if (m_fs.rise_tag > _seg_len)
        m_fs.rise_tag = _seg_len;
    Adafruit_NeoPixel_fill(m_fs.bgc, _seg->start, _seg_len);

    for (i = 0; i < m_fs.c_pos; i++) //上升点亮灯带
    {
        uint32_t color = WS2812FX_color_wheel(
            ((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
        seg_set_pixel((uint16_t)i, color);
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    if (m_fs.act == E_RISE) {
        if (m_fs.c_pos < m_fs.rise_tag) //-1是留一个点位置给顶端显示白点
        {
            m_fs.c_pos++;

        } else //到达顶端
        {
            m_fs.act = E_TOP;
            if (m_fs.rise_tag > m_fs.top_pos) //刷新顶端值
            {
                m_fs.top_pos = m_fs.rise_tag - 1;
            }
            m_fs.rise_tag = 0;
        }
        // voice_c%=voice_trg;

    } else {
        if (m_fs.fall_sp >= 3) {
            m_fs.fall_sp = 0;
            if (m_fs.c_pos > 0)
                m_fs.c_pos--;
            // WS2812FX_setPixelColor( m_fs.c_pos, m_fs.bgc);  //下降填充背景颜色
        }
        m_fs.fall_sp++;
    }

    if (m_fs.rise_tag > m_fs.c_pos && m_fs.rise_tag > 0) {
        m_fs.act = E_RISE;
    } else {
        m_fs.act = E_TOP;
    }

    return (get_max_sp());
}

extern u8 close_music;
uint16_t music_fs_green_blue(void)
{
    uint16_t i;
    uint8_t size = 1 << SIZE_OPTION;
    uint8_t param;
    param = _seg_len;
    uint32_t color;

#if 0
    static uint8_t curr_level = 0;
    if (curr_level < m_fs.rise_tag)
        curr_level++;
    else if (curr_level > m_fs.rise_tag)
        curr_level--;

    Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);

    color = BLUE;
    for (uint8_t index = 0; index < _seg_len; index++)
    {
        if (curr_level > index)
            WS2812FX_setPixelColor(_seg->start + index, color);
    }

    return 10;
#endif

    uint8_t sineIncr = max(1, (256 / param) * size);

    if (m_fs.rise_tag > _seg_len)
        m_fs.rise_tag = _seg_len;
    Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);

    if (close_music)
        m_fs.c_pos = 0;

    for (i = 0; i < m_fs.c_pos; i++) //上升点亮灯带
    {
        int lum = (int)Adafruit_NeoPixel_sine8(
            ((i + _seg_rt->counter_mode_step) * sineIncr));

        if (i < (4 * USER_WS2812_SEGMENT_1_LEN / 19)) {
            color = WS2812FX_color_blend(BLUE, BLUE, lum);
        } else if (i >= (4 * USER_WS2812_SEGMENT_1_LEN / 19) &&
                   i < (13 * USER_WS2812_SEGMENT_1_LEN / 19)) {
            color = WS2812FX_color_blend(GREEN, GREEN, lum);
        } else {
            color = WS2812FX_color_blend(RED, RED, lum);
        }

        // if(IS_REVERSE)
        {
            WS2812FX_setPixelColor(_seg->start + i, color);
        }
        // else
        // {
        //   WS2812FX_setPixelColor(_seg->stop - i,  color);
        // }
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0x1FF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    if (m_fs.act == E_RISE) {
        if (m_fs.c_pos < m_fs.rise_tag) { // -1是留一个点位置给顶端显示白点
            m_fs.c_pos++;
        } else { // 到达顶端
            m_fs.act = E_TOP;
            if (m_fs.rise_tag > m_fs.top_pos) //刷新顶端值
            {
                m_fs.top_pos = m_fs.rise_tag - 1;
            }
            m_fs.rise_tag = 0;
        }
    } else {
        if (m_fs.c_pos > 1)
            m_fs.c_pos -= 1;
    }

    if (m_fs.rise_tag > m_fs.c_pos && m_fs.rise_tag > 0) {
        m_fs.act = E_RISE;
    } else {
        m_fs.act = E_TOP;
    }

    return 10;
}

uint16_t music_fs_green_blue2(void)
{
    uint16_t i;
    uint8_t size = 1 << SIZE_OPTION;
    uint8_t param;
    param = _seg_len;
    uint32_t color;
    uint8_t sineIncr = max(1, (256 / param) * size);

    if (m_fs2.rise_tag > _seg_len)
        m_fs2.rise_tag = _seg_len;
    Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);

    if (close_music)
        m_fs2.c_pos = 0;

    for (i = 0; i < m_fs2.c_pos; i++) //上升点亮灯带
    {
        int lum = (int)Adafruit_NeoPixel_sine8(
            ((i + _seg_rt->counter_mode_step) * sineIncr));

        if (i < (16 * USER_WS2812_SEGMENT_2_LEN / 60)) {
            color = WS2812FX_color_blend(BLUE, BLUE, lum);
        } else if (i >= (16 * USER_WS2812_SEGMENT_2_LEN / 60) &&
                   i < (52 * USER_WS2812_SEGMENT_2_LEN / 60)) {
            color = WS2812FX_color_blend(GREEN, GREEN, lum);
        } else {
            color = WS2812FX_color_blend(RED, RED, lum);
        }
        WS2812FX_setPixelColor(_seg->start + i, color);
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0x1FF;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    if (m_fs2.act == E_RISE) {
        if (m_fs2.c_pos < m_fs2.rise_tag) //-1是留一个点位置给顶端显示白点
        {
            m_fs2.c_pos += 2;
        } else //到达顶端
        {
            m_fs2.act = E_TOP;
            if (m_fs2.rise_tag > m_fs2.top_pos) //刷新顶端值
            {
                m_fs2.top_pos = m_fs2.rise_tag - 2;
            }
            m_fs2.rise_tag = 0;
        }
    } else {
        if (m_fs2.c_pos > 2)
            m_fs2.c_pos -= 2;
    }

    if (m_fs2.rise_tag > m_fs2.c_pos && m_fs2.rise_tag > 0) {
        m_fs2.act = E_RISE;
    } else {
        m_fs2.act = E_TOP;
    }

    return 10;
}

// 渐亮，适用纯色效果
// c:目标颜色
// f：完成标志
uint32_t fade_in(uint32_t c, uint8_t *f)
{
    static float i = 1;
    uint8_t r, g, b;
    r = c >> 16;
    g = c >> 8;
    b = c >> 0;

    r = r * (i) / 255;
    g = g * (i) / 255;
    b = b * (i) / 255;
    if (i < 128)
        i = i * 2;
    else
        i = i * 1.2;
    *f = 0;
    if (i >= 255) {
        i = 1;
        *f = 1;
        return c;
    }

    c = r << 16 | g << 8 | b;
    return c;
}

uint32_t fu_fade_in(uint32_t c, uint8_t *f)
{
    static float i1 = 1;
    uint8_t fu_r, fu_g, fu_b;
    fu_r = c >> 16;
    fu_g = c >> 8;
    fu_b = c >> 0;

    fu_r = fu_r * (i1) / 255;
    fu_g = fu_g * (i1) / 255;
    fu_b = fu_b * (i1) / 255;
    if (i1 < 128)
        i1 = i1 * 2;
    else
        i1 = i1 * 1.2;
    *f = 0;
    if (i1 >= 255) {
        i1 = 1;
        *f = 1;
        return c;
    }

    c = fu_r << 16 | fu_g << 8 | fu_b;
    return c;
}

/* 开幕式 ,支持多种颜色
1、慢慢渐亮到目标颜色
2、拉开帷幕
3、完成开幕后是全黑的
4、开始新的开幕，重复从“1”开始
*/
uint16_t open_effect(void)
{
    uint8_t f;
    if (_seg_rt->counter_mode_step == 0) {
        Adafruit_NeoPixel_fill(fade_in(_seg->colors[_seg_rt->aux_param], &f),
                               _seg->start, _seg_len);
        if (f == 0)
            return (_seg->speed);
    }

    WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step, BLACK);
    WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step, BLACK);

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %=
        (_seg_len + 1) /
        2; //两端各走半段，奇数段长时中间那颗多写一次，保证整段都被清到
    if (_seg_rt->counter_mode_step == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }
    return (_seg->speed);
}
uint16_t fu_open_effect(void)
{
    uint8_t f1;
    if (_seg_rt->counter_mode_step == 0) {
        Adafruit_NeoPixel_fill(
            fu_fade_in(_seg->colors[_seg_rt->aux_param], &f1), _seg->start,
            _seg_len);
        if (f1 == 0)
            return (_seg->speed);
    }

    WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step, BLACK);
    WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step, BLACK);

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %=
        (_seg_len + 1) / 2; //两端各走半段，奇数段长时中间那颗多写一次
    if (_seg_rt->counter_mode_step == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }
    return (_seg->speed);
}

/* 闭幕式 ,支持多种颜色*/
uint16_t close_effect(void)
{
    if (_seg_rt->counter_mode_step == 0) {
        _seg_rt->aux_param3++;
        if (_seg_rt->aux_param3 < 9) {

            WS2812FX_fade_out_targetColor(BLACK);
            return (_seg->speed);
        }
        _seg_rt->aux_param3 = 0;
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }
    WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                           _seg->colors[_seg_rt->aux_param]);
    WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step,
                           _seg->colors[_seg_rt->aux_param]);

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %=
        (_seg_len + 1) / 2; //两端各走半段，段尾那颗必须被清到

    return (_seg->speed);
}

/* [已屏蔽-死代码] multi_dot_running() 无任何调用点，且内部 counter_mode_step %= 5
   存在与 led_scene_dot_running1/2 相同的赋值钳位缺陷(段长%5==4时冻结)。
   现用 #if 0 屏蔽，保留源码以便将来需要时查阅；若要启用请先修复该缺陷。 */
#if 0
/* 多个点跑马 ，点和点直接固定间隔5，支持每个点不同颜色，支持设置背景色*/
// _seg->colors[0] 马仔的颜色
// _seg->colors[1] 最后一个颜色为背景色
uint16_t multi_dot_running(void)
{


  uint32_t color;

  uint16_t i;
  for(i=0; i< _seg_len; i++)
  {
    if(_seg_rt->aux_param3 == 0)
    {
      // if(_seg_rt->counter_mode_step % 1==0)
      {
        // _seg_rt->counter_mode_step = 0;
        _seg_rt->aux_param3 = 1;
      }
      /* 0-_seg->c_n-2 是前景色 */
      color = _seg->colors[_seg_rt->aux_param2_ex];
      _seg_rt->aux_param2_ex++;
      _seg_rt->aux_param2_ex %= _seg->c_n-1;
      // color = WS2812FX_color_wheel(_seg_rt->aux_param2_ex+=70);//随机颜色
    }
    else
    {
      /* 构造背景色 */
      if(_seg_rt->counter_mode_step %= 5)
      {
        // _seg_rt->counter_mode_step = 0;

        _seg_rt->aux_param3 = 0;
      }
      /* 最后一个颜色是背景色 */
      color = _seg->colors[_seg->c_n-1];
    }

    if(IS_REVERSE) //反向
    {
      WS2812FX_setPixelColor(_seg->start + i, color);
    }
    else
    {
      WS2812FX_setPixelColor(_seg->stop - i, color);
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % _seg_len;
  }
  _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % _seg_len;
  return (_seg->speed );
}
#endif /* multi_dot_running 死代码屏蔽结束 */

/* 跑马前景色换色节拍：每隔多少帧切换一次前景色。
   段1/段2 都用公共帧计数器 counter_mode_call 推导前景色索引，
   与各自段长无关，保证两段同步换色。 */
#define DOT_RUNNING_COLOR_HOLD_FRAMES 15

uint16_t led_scene_dot_running1(void)
{
    uint32_t color;

    uint16_t i;
    for (i = 0; i < _seg_len; i++) {
        if (_seg_rt->aux_param3 == 0) {
            _seg_rt->aux_param3 = 1;
            /* 0-_seg->c_n-2 是前景色 */

            color = _seg->colors[_seg_rt->aux_param2_ex];
            // _seg_rt->aux_param2_ex++;
            // _seg_rt->aux_param2_ex %= _seg->c_n-1;

        } else {
            /* 构造背景色 */
            /* 修正: 原为 %= 5 (赋值)会把计数器钳位到0-4导致段长%5==4时冻结, 改为取模判断 */
            if (_seg_rt->counter_mode_step % 5 == 0) {
                _seg_rt->aux_param3 = 0;
            }
            /* 最后一个颜色是背景色 */
            color = _seg->colors[_seg->c_n - 1];
        }

        if (IS_REVERSE) //反向
        {
            WS2812FX_setPixelColor(_seg->start + i, color);
        } else {
            WS2812FX_setPixelColor(_seg->stop - i, color);
        }
        _seg_rt->counter_mode_step =
            (_seg_rt->counter_mode_step + 1) % _seg_len;
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % _seg_len;
    // printf("_seg_rt->counter_mode_step =%d",_seg_rt->counter_mode_step);

    /* 用公共帧计数器决定前景色, 保证与段2(两边)同步换色 */
    _seg_rt->aux_param2_ex = (uint16_t)((_seg_rt->counter_mode_call /
                                         DOT_RUNNING_COLOR_HOLD_FRAMES) %
                                        (_seg->c_n - 1));

    return (_seg->speed);
}

extern const u8 huancai2_num;
uint16_t led_scene_dot_running2(void)
{
    uint32_t color;
    uint16_t i;
    for (i = 0; i < _seg_len; i++) {
        if (_seg_rt->aux_param3 == 0) {
            _seg_rt->aux_param3 = 1;
            /* 0-_seg->c_n-2 是前景色 */

            color = _seg->colors[_seg_rt->aux_param2_ex];
        } else {
            /* 构造背景色 */
            /* 修正: 原为 %= 5 (赋值)会把计数器钳位到0-4导致段长%5==4(如84)时冻结, 改为取模判断 */
            if (_seg_rt->rgbw_counter_mode_step % 5 == 0) {
                _seg_rt->aux_param3 = 0;
            }
            /* 最后一个颜色是背景色 */
            color = _seg->colors[_seg->c_n - 1];
        }

        if (IS_REVERSE) //反向
        {
            WS2812FX_setPixelColor(_seg->start + i, color);
        } else {
            WS2812FX_setPixelColor(_seg->stop - i, color);
        }
        _seg_rt->rgbw_counter_mode_step =
            (_seg_rt->rgbw_counter_mode_step + 1) % _seg_len;
    }
    _seg_rt->rgbw_counter_mode_step =
        (_seg_rt->rgbw_counter_mode_step + 1) % _seg_len;

    /* 用公共帧计数器决定前景色，保证与段1同步换色 */
    _seg_rt->aux_param2_ex = (uint16_t)((_seg_rt->counter_mode_call /
                                         DOT_RUNNING_COLOR_HOLD_FRAMES) %
                                        (_seg->c_n - 1));

    return (_seg->speed);
}

//奥维斯的三个客制效果 10个灯，3个灯跑动
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t led_scene_dot_running(void)
{

    // printf("_seg_rt->counter_mode_step = %d",_seg_rt->counter_mode_step);
    static qiehuan_color = 0;
    if (_seg_rt->counter_mode_step == 3 && _seg->c_n > 2) {
        qiehuan_color++;
        if (qiehuan_color == 2) {
            qiehuan_color = 0;
            _seg_rt->aux_param++;
            _seg_rt->aux_param %= _seg->c_n;
        }
    }

    int w1 = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r1 = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g1 = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b1 = _seg->colors[_seg_rt->aux_param] & 0xff;

    if (_seg_rt->counter_mode_step >= 3) {
        _seg_rt->counter_mode_step = 0;
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
        WS2812FX_setPixelColor_rgbw(_seg->start + _seg_rt->counter_mode_step,
                                    r1, g1, b1, w1);
        WS2812FX_setPixelColor_rgbw(
            _seg->start + _seg_rt->counter_mode_step + 3, r1, g1, b1, w1);
        WS2812FX_setPixelColor_rgbw(
            _seg->start + _seg_rt->counter_mode_step + 7, r1, g1, b1, w1);
    }

    WS2812FX_setPixelColor_rgbw(_seg->start + _seg_rt->counter_mode_step, r1,
                                g1, b1, w1);
    WS2812FX_setPixelColor_rgbw(_seg->start + _seg_rt->counter_mode_step + 3,
                                r1, g1, b1, w1);
    WS2812FX_setPixelColor_rgbw(_seg->start + _seg_rt->counter_mode_step + 7,
                                r1, g1, b1, w1);

    if (_seg_rt->counter_mode_step > 0) {
        WS2812FX_setPixelColor_rgbw(
            _seg->start + _seg_rt->counter_mode_step - 1, 0, 0, 0, 0);
        WS2812FX_setPixelColor_rgbw(
            _seg->start + _seg_rt->counter_mode_step + 3 - 1, 0, 0, 0, 0);
        WS2812FX_setPixelColor_rgbw(
            _seg->start + _seg_rt->counter_mode_step + 7 - 1, 0, 0, 0, 0);
    }

    _seg_rt->counter_mode_step++;

    return (_seg->speed);
}
#endif

//流星长度
#define MAX_RATE 12
// 单色流水效果,流星雨  循环
uint16_t meteor_signle_c(void)
{
    uint16_t index;
    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    // const uint8_t rate[MAX_RATE] = {100,75,45,30,20,15,10,7,5,3,2,0,0,0,0,0,0};
    const uint8_t rate[MAX_RATE] = {100, 75, 45, 15, 7, 0, 0, 0, 0,
                                    0,   0,  0,  0,  0, 0, 0, 0};

    // _seg_rt->aux_param3++;
    // if(_seg_rt->aux_param3 < 9 )
    // {
    //   i = 0;
    //   // _seg->options |= FADE_XSLOW;
    //   /* 渐灭当前灯 */
    //   WS2812FX_fade_out_targetColor( BLACK);
    //   return (_seg->speed );
    // }

    int w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param] & 0xff;
    if (IS_REVERSE) //反向
    {
        WS2812FX_copyPixels(_seg->start, _seg->start + 1, _seg_len - 1);
    } else {
        WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
    }

    // if(_seg_rt->counter_mode_step == 0)
    // for( index = _seg->start; index < _seg->stop; index++)
    // index = _seg_rt->counter_mode_step;
    {
        r1 = r * rate[i] / 100;
        g1 = g * rate[i] / 100;
        b1 = b * rate[i] / 100;
        w1 = w * rate[i] / 100;

        if (IS_REVERSE) //反向
        {
            WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1);
        } else {
            WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
        }

        i++;
        i %= MAX_RATE;
        if (i == 0) {
            _seg_rt->aux_param++;
            _seg_rt->aux_param %= _seg->c_n;
        }
        // if(i>0)
        // i--;
        // else
        // i = MAX_RATE-1;
    }
    // _seg_rt->counter_mode_step++;
    // _seg_rt->counter_mode_step %= _seg_len;

    return (_seg->speed);
}

uint16_t meteor_signle_c2(void)
{
    uint16_t index;
    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[MAX_RATE] = {100, 75, 45, 15, 7, 0, 0, 0, 0,
                                    0,   0,  0,  0,  0, 0, 0, 0};
    // _seg_rt->aux_param3++;
    // if(_seg_rt->aux_param3 < 9 )
    // {
    //   i = 0;
    //   // _seg->options |= FADE_XSLOW;
    //   /* 渐灭当前灯 */
    //   WS2812FX_fade_out_targetColor( BLACK);
    //   return (_seg->speed );
    // }

    int w = (_seg->colors[_seg_rt->aux_param2_ex] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param2_ex] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param2_ex] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param2_ex] & 0xff;

    WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);

    i++;
    i %= MAX_RATE;
    if (i == 0) {
        _seg_rt->aux_param2_ex++;
        _seg_rt->aux_param2_ex %= _seg->c_n;
    }

    return (_seg->speed);
}
//流星长度
#define m_MAX_RATE 12
// _seg->colors[0] 流星颜色
// _seg->colors[1]背景色
// 带有背景色的流星，每次只有一个流星，流星时间间隔3秒
uint16_t meteor_bc(void)
{

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;

    const uint8_t rate[m_MAX_RATE] = {100, 70, 45, 30, 20, 15,
                                      10,  7,  5,  4,  3,  2};
    // const uint8_t rate[meteor_len] = {100,60,45,30,20,15,10,7,5,4};  //亮度值 0-100
    int w = (_seg->colors[0] >> 24) & 0xff;
    int r = (_seg->colors[0] >> 16) & 0xff;
    int g = (_seg->colors[0] >> 8) & 0xff;
    int b = _seg->colors[0] & 0xff;
    if (_seg_rt->aux_param == 0) {
        i = 0;
        _seg_rt->aux_param = 1;
        Adafruit_NeoPixel_fill(_seg->colors[1], _seg->start, _seg_len);
    }

    WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    if (i >= m_MAX_RATE) {
        r1 = _seg->colors[1] >> 16;
        g1 = _seg->colors[1] >> 8;
        b1 = _seg->colors[1] >> 0;
    }
    WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
    if (i < m_MAX_RATE)
        i++;

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg_len - 1 + m_MAX_RATE * 2;

    if (_seg_rt->counter_mode_step == 0) {
        i = 0;
    }

    return (_seg->speed);
}

//单色流星
/**
 * @brief
 *
 * @return uint16_t
 */
uint16_t single_color_meteor(void)
{

    static uint8_t i = 0;
    uint8_t size = 1 << SIZE_OPTION;
    uint8_t meteor_len = 12;
    if (size == 1) {
        meteor_len = 3;
    } else if (size == 2) {
        meteor_len = 5;
    } else if (size == 4) {
        meteor_len = 6;
    } else if (size == 8) {
        meteor_len = 12;
    }
    if (_seg_rt->counter_mode_step ==
        0) //该判断放在这里，解决效果切换时，立即切换
    {
        i = 0;
        SET_CYCLE;
        // fc_effect.mode_cycle = 1;
    }
    if ((get_effect_p() == 1) &&
        (fc_effect.mode_cycle == 1)) //计时中 && 完成一个循环
    {
        return (_seg->speed);
    }
    uint32_t r1 = 0, g1 = 0, b1 = 0, w1 = 0; //必须初始化
    int w = 0, r = 0, g = 0, c = 0, b = 0;   //必须初始化
    const uint8_t rate[MAX_RATE] = {100, 60, 45, 30, 20, 15,
                                    10,  7,  5,  4,  1,  1}; //亮度值 0-100

    //灯的颜色
    w = (_seg->colors[0] >> 24) & 0xff;
    r = (_seg->colors[0] >> 16) & 0xff;
    g = (_seg->colors[0] >> 8) & 0xff;
    b = _seg->colors[0] & 0xff;

    if (IS_REVERSE) //反向流水
        WS2812FX_move_reverse(_seg->start, _seg->stop);
    else
        WS2812FX_move_forward(_seg->start, _seg->stop);

    if (i < meteor_len) //避免数组溢出
    {
        r1 = r * rate[i] / 100;
        g1 = g * rate[i] / 100;
        b1 = b * rate[i] / 100;
        w1 = w * rate[i] / 100;
        i++;
    }

    if (IS_REVERSE)                                              //反向流水
        WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1); //反向
    else
        WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg_len + meteor_len;

    if (_seg_rt->counter_mode_step == 0)
        fc_effect.mode_cycle = 1;

    return (_seg->speed);
}

//跳变流星
uint16_t jump_meteor(void)
{
    static uint8_t i = 0;
    if (_seg_rt->counter_mode_step == 0) {
        i = 0;
        SET_CYCLE;
        // fc_effect.mode_cycle = 1;
    }

    //-------------------- 周期 ---------------------------------------------
    if ((get_effect_p() == 1) &&
        (fc_effect.mode_cycle == 1)) //计时中 && 完成一个循环
    {
        return (_seg->speed);
    }
    // uint8_t size = (SIZE_OPTION << 1) + 1;

    uint32_t r1 = 0, g1 = 0, b1 = 0, w1 = 0; //必须初始化
    int w = 0, r = 0, g = 0, c = 0, b = 0;   //必须初始化

    // const uint8_t rate[MAX_RATE] = {100,50,40,30,20,10};  //亮度值 0-100
    const uint8_t rate[MAX_RATE] = {100, 60, 45, 30, 20,
                                    15,  10, 7,  5,  4}; //亮度值 0-100

    uint8_t n;

    //---------------------- 效果过程 --------------------------------------
    w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    b = _seg->colors[_seg_rt->aux_param] & 0xff;

    WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1); //颜色平移

    //调节亮度
    if (i < MAX_RATE) //避免数组溢出
    {
        r1 = r * rate[i] / 100;
        g1 = g * rate[i] / 100;
        b1 = b * rate[i] / 100;
        w1 = w * rate[i] / 100;
        i++;
    }

    WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1); //颜色值
    //整段变色
    // n = _seg_rt->counter_mode_step;
    // if((n % (fc_effect.led_num / _seg->c_n) )== 0)  //6是流星的长度，根据流星长度而变
    n = _seg_rt->counter_mode_step % (3);
    // n =  _seg_rt->counter_mode_step % (fc_effect.led_num / _seg->c_n);
    if (n == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n; //颜色数量

        for (uint8_t m = 0, i = 0; m < MAX_RATE; m++, i++) {
            w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
            r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
            g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
            b = _seg->colors[_seg_rt->aux_param] & 0xff;

            r1 = r * rate[i] / 100;
            g1 = g * rate[i] / 100;
            b1 = b * rate[i] / 100;
            w1 = w * rate[i] / 100;
            // if(_seg_rt->counter_mode_step < 15)
            if ((_seg_rt->counter_mode_step >= m) &&
                ((_seg_rt->counter_mode_step - m) < _seg_len))
                seg_set_pixel_rgbw((uint16_t)(_seg_rt->counter_mode_step - m),
                                   r1, g1, b1, w1); //颜色值
        }
    }

    //----------------- 结束条件 ------------------------------------------

    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg_len + MAX_RATE;
    if (_seg_rt->counter_mode_step == 0)
        fc_effect.mode_cycle = 1;

    return (_seg->speed);
}

//渐变流星
int gadual_step = 0;
uint32_t get_color_ad(uint8_t ad_step)
{

    static uint8_t index;
    static uint32_t c0, c1;
    int lum = gadual_step;
    uint32_t color;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0
    if (_seg_rt->aux_param == 0) {
        _seg_rt->aux_param = 1;
        index = 0;
        c1 = _seg->colors[index];
        index++;
        c0 = _seg->colors[index];
    }
    // c1目标颜色
    color = WS2812FX_color_blend(c1, c0, lum);
    if (gadual_step == 256) {

        index++;
        index %= _seg->c_n; //颜色池的颜色数量
        c1 = _seg->colors[index];
    }
    gadual_step += ad_step; //修改渐变速度
    if (gadual_step > 511) {

        gadual_step = 0;
        index++;
        index %= _seg->c_n; //颜色池的颜色数量
        c0 = _seg->colors[index];
    }
    return color;
}

//使用子函数思路
//流星一部分， 获取渐变颜色一部分
uint16_t gradual_meteor(void)
{
    static uint8_t i = 0;
    if (_seg_rt->counter_mode_step == 0) {
        i = 0;
        SET_CYCLE;
        // fc_effect.mode_cycle = 1;
        // gadual_step = 0; //新的周期
    }

    if ((get_effect_p() == 1) &&
        (fc_effect.mode_cycle == 1)) //计时中 && 完成一个循环
    {
        return (_seg->speed);
    }

    uint32_t r1 = 0, g1 = 0, b1 = 0, w1 = 0; //必须初始化
    int w = 0, r = 0, g = 0, c = 0, b = 0;   //必须初始化
    // const uint8_t rate[MAX_RATE] = {100,50,40,30,20,10};  //亮度值 0-100
    const uint8_t rate[MAX_RATE] = {100, 60, 45, 30, 20,
                                    15,  10, 7,  5,  4}; //亮度值 0-100

    uint32_t color;
    //获取颜色
    color = get_color_ad(20);
    w = (color >> 24) & 0xff;
    r = (color >> 16) & 0xff;
    g = (color >> 8) & 0xff;
    b = color & 0xff;

    WS2812FX_copyPixels(_seg->start + 1, _seg->start,
                        _seg_len - 1); //颜色平移  控制流星移动

    //调节亮度
    if (i < MAX_RATE) //避免数组溢出
    {
        r1 = r * rate[i] / 100;
        g1 = g * rate[i] / 100;
        b1 = b * rate[i] / 100;
        w1 = w * rate[i] / 100;
        i++;
    }

    WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1); //颜色值
    if (_seg_rt->counter_mode_step > 5)
    //  if(_seg_rt->counter_mode_step > (fc_effect.led_num / _seg->c_n))
    {
        for (int n = 0, i = 0; n < MAX_RATE; n++, i++) //i和n都是流星的长度
        {
            // color = get_color_ad(5);
            w = (color >> 24) & 0xff;
            r = (color >> 16) & 0xff;
            g = (color >> 8) & 0xff;
            b = color & 0xff;

            r1 = r * rate[i] / 100;
            g1 = g * rate[i] / 100;
            b1 = b * rate[i] / 100;
            w1 = w * rate[i] / 100;
            if ((_seg_rt->counter_mode_step >= n) &&
                ((_seg_rt->counter_mode_step - n) < _seg_len))
                seg_set_pixel_rgbw((uint16_t)(_seg_rt->counter_mode_step - n),
                                   r1, g1, b1, w1); //颜色值
        }
    }

    //控制灯的流动长度
    _seg_rt->counter_mode_step++;
    _seg_rt->counter_mode_step %= _seg_len + MAX_RATE;

    if (_seg_rt->counter_mode_step == 0)
        fc_effect.mode_cycle = 1;

    return (_seg->speed);
}

/* -------------------------------ws2812fx自带效果----------------------------------- */
/* #define	FX_MODE_STATIC			0		//静态-无闪烁。只是普通的老式静电灯。
#define	FX_MODE_BLINK			1		//眨眼-正常眨眼。50%的开/关时间。
#define	FX_MODE_BREATH			2		//呼吸-进行众所周知的i-设备的“备用呼吸”。固定速度。
#define	FX_MODE_COLOR_WIPE			3		//颜色擦除-在每个LED灯亮起后点亮所有LED灯。然后按顺序关闭它们。重复
#define	FX_MODE_COLOR_WIPE_INV			4		//颜色擦除反转-与颜色擦除相同，只是交换开/关颜色。
#define	FX_MODE_COLOR_WIPE_REV			5		//颜色擦除反转-在每个LED点亮后点亮所有LED。然后按相反的顺序关闭它们。重复
#define	FX_MODE_COLOR_WIPE_REV_INV			6		//颜色擦除反转-与颜色擦除反转相同，除了交换开/关颜色。
#define	FX_MODE_COLOR_WIPE_RANDOM			7		//颜色擦除随机-将所有LED依次切换为随机颜色。然后用另一种颜色重新开始。
#define	FX_MODE_RANDOM_COLOR			8		//随机颜色-以一种随机颜色点亮所有LED。然后将它们切换到下一个随机颜色。
#define	FX_MODE_SINGLE_DYNAMIC			9		//单一动态-以随机颜色点亮每个LED。将一个随机LED逐个更改为随机颜色。
#define	FX_MODE_MULTI_DYNAMIC			10		//多动态-以随机颜色点亮每个LED。将所有LED同时更改为新的随机颜色。
#define	FX_MODE_RAINBOW			11		//彩虹-通过彩虹同时循环所有LED。
#define	FX_MODE_RAINBOW_CYCLE			12		//彩虹循环-在整个LED串上循环彩虹。
#define	FX_MODE_SCAN			13		//扫描-来回运行单个像素。
#define	FX_MODE_DUAL_SCAN			14		//双扫描-在相反方向来回运行两个像素。
#define	FX_MODE_FADE			15		//淡入淡出-使LED灯再次淡入淡出。
#define	FX_MODE_THEATER_CHASE			16		//剧场追逐——剧场风格的爬行灯。灵感来自Adafruit的例子。
#define	FX_MODE_THEATER_CHASE_RAINBOW			17		//剧院追逐彩虹-剧院风格的彩虹效果爬行灯。灵感来自Adafruit的例子。
#define	FX_MODE_RUNNING_LIGHTS			18		//运行灯光-运行灯光效果与平滑正弦过渡。
#define	FX_MODE_TWINKLE			19		//闪烁-闪烁几个LED灯，重置，重复。
#define	FX_MODE_TWINKLE_RANDOM			20		//闪烁随机-以随机颜色闪烁多个LED，打开、重置、重复。
#define	FX_MODE_TWINKLE_FADE			21		//闪烁淡出-闪烁几个LED，淡出。
#define	FX_MODE_TWINKLE_FADE_RANDOM			22		//闪烁淡出随机-以随机颜色闪烁多个LED，然后淡出。
#define	FX_MODE_SPARKLE			23		//闪烁-每次闪烁一个LED。
#define	FX_MODE_FLASH_SPARKLE			24		//闪烁-以选定颜色点亮所有LED。随机闪烁单个白色像素。
#define	FX_MODE_HYPER_SPARKLE			25		//超级火花-像闪光火花。用更多的闪光。
#define	FX_MODE_STROBE			26		//频闪-经典的频闪效果。
#define	FX_MODE_STROBE_RAINBOW			27		//频闪彩虹-经典的频闪效果。骑自行车穿越彩虹。
#define	FX_MODE_MULTI_STROBE			28		//多重选通-具有不同选通计数和暂停的选通效果，由速度设置控制。
#define	FX_MODE_BLINK_RAINBOW			29		//闪烁彩虹-经典的闪烁效果。骑自行车穿越彩虹。
#define	FX_MODE_CHASE_WHITE			30		//追逐白色——白色上的颜色。
#define	FX_MODE_CHASE_COLOR			31		//追逐颜色-白色在颜色上奔跑。
#define	FX_MODE_CHASE_RANDOM			32		//Chase Random-白色跑步，然后是随机颜色。
#define	FX_MODE_CHASE_RAINBOW			33		//追逐彩虹——白色在彩虹上奔跑。
#define	FX_MODE_CHASE_FLASH			34		//Chase Flash（追逐闪光）-在彩色屏幕上运行的白色闪光。
#define	FX_MODE_CHASE_FLASH_RANDOM			35		//Chase Flash Random（随机闪烁）：白色闪烁，然后是随机颜色。
#define	FX_MODE_CHASE_RAINBOW_WHITE			36		//追逐彩虹白色-彩虹在白色上奔跑。
#define	FX_MODE_CHASE_BLACKOUT			37		//Chase Blackout-黑色在颜色上运行。
#define	FX_MODE_CHASE_BLACKOUT_RAINBOW			38		//追逐遮光彩虹-黑色在彩虹上奔跑。
#define	FX_MODE_COLOR_SWEEP_RANDOM			39		//颜色扫描随机-从条带开始和结束交替引入的随机颜色。
#define	FX_MODE_RUNNING_COLOR			40		//运行颜色-交替运行颜色/白色像素。
#define	FX_MODE_RUNNING_RED_BLUE			41		//运行红蓝-交替运行红/蓝像素。
#define	FX_MODE_RUNNING_RANDOM			42		//随机运行-随机彩色像素运行。
#define	FX_MODE_LARSON_SCANNER			43		//拉森扫描仪-K.I.T.T。
#define	FX_MODE_COMET			44		//彗星——从一端发射彗星。
#define	FX_MODE_FIREWORKS			45		//烟花-烟花火花。
#define	FX_MODE_FIREWORKS_RANDOM			46		//烟花随机-随机彩色烟花火花。
#define	FX_MODE_MERRY_CHRISTMAS			47		//圣诞快乐-绿色/红色像素交替运行。
#define	FX_MODE_FIRE_FLICKER			48		//火焰闪烁-火焰闪烁效果。就像在刺骨的风中。
#define	FX_MODE_FIRE_FLICKER_SOFT			49		//火焰闪烁（软）-火焰闪烁效果。跑得更慢/更柔和。
#define	FX_MODE_FIRE_FLICKER_INTENSE			50		//火焰闪烁（强烈）-火焰闪烁效果。更多颜色范围。
#define	FX_MODE_CIRCUS_COMBUSTUS			51		//Circus Combustitus-交替运行白/红/黑像素。
#define	FX_MODE_HALLOWEEN			52		//万圣节-交替运行橙色/紫色像素。
#define	FX_MODE_BICOLOR_CHASE			53		//双色追逐-背景色上运行的两个LED。
#define	FX_MODE_TRICOLOR_CHASE			54		//三色追逐-交替运行三色像素。
#define	FX_MODE_CUSTOM			55  // keep this for backward compatiblity		//闪烁福克斯-灯光随机淡入淡出。
#define	FX_MODE_CUSTOM_0			55  // custom modes need to go at the end		//通过63。自定义-最多八个用户创建的自定义效果。 */
/*
 * Random flickering.
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_fire_flicker(void)
{
    return WS2812FX_fire_flicker(3);
}

/*
* Random flickering, less intensity.
*/
uint16_t WS2812FX_mode_fire_flicker_soft(void)
{
    return WS2812FX_fire_flicker(6);
}
#endif

/*
* Random flickering, more intensity.
*/
uint16_t WS2812FX_mode_fire_flicker_intense(void)
{
    return WS2812FX_fire_flicker(1);
}

/*
 * Random colored firework sparks.
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_fireworks_random(void)
{
    return WS2812FX_fireworks(WS2812FX_color_wheel(WS2812FX_random8()));
}
#endif

/*
 * Firework sparks.
 */
uint16_t WS2812FX_mode_fireworks(void)
{
    uint32_t color = BLACK;
    do { // randomly choose a non-BLACK color from the colors array
        color = _seg->colors[WS2812FX_random8_lim(MAX_NUM_COLORS)];
    } while (color == BLACK);
    return WS2812FX_fireworks(color);
}

/*
 * Firing comets from one end.
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_comet(void)
{
    WS2812FX_fade_out();

    if (IS_REVERSE) {
        WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step,
                               _seg->colors[0]);
    } else {
        WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                               _seg->colors[0]);
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % _seg_len;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    return (_seg->speed / _seg_len);
}
#endif

/*
 * K.I.T.T.
 */
uint16_t WS2812FX_mode_larson_scanner(void)
{

    static u32 color = RED;
    _seg->options = FADE_XFAST;
    WS2812FX_fade_out();
    if (_seg_rt->aux_param == 0) {
        color = RED;
    } else if (_seg_rt->aux_param == 1) {
        color = GREEN;
    } else if (_seg_rt->aux_param == 2) {
        color = BLUE;
    } else if (_seg_rt->aux_param == 3) {
        color = YELLOW;
    } else if (_seg_rt->aux_param == 4) {
        color = CYAN;
    } else if (_seg_rt->aux_param == 5) {
        color = PURPLE;
    } else if (_seg_rt->aux_param == 6) {
        color = WHITE;
    }

    if (_seg_rt->counter_mode_step < _seg_len) {

        WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step, color);

    } else {
        uint16_t index = (_seg_len * 2) - _seg_rt->counter_mode_step - 2;

        WS2812FX_setPixelColor(_seg->start + index, color);
    }

    _seg_rt->counter_mode_step++;
    if (_seg_rt->counter_mode_step >= (uint16_t)((_seg_len * 2) - 2)) {
        _seg_rt->counter_mode_step = 0;
        _seg_rt->aux_param++;

        _seg_rt->aux_param %= 7;

        SET_CYCLE;
    }

    // return (_seg->speed/2);
    return (_seg->speed / (_seg_len));

    // WS2812FX_fade_out();

    // if(_seg_rt->counter_mode_step < _seg_len) {
    //   if(IS_REVERSE) {
    //     WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step, _seg->colors[0]);
    //   } else {
    //     WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step, _seg->colors[0]);
    //   }
    // } else {
    //   uint16_t index = (_seg_len * 2) - _seg_rt->counter_mode_step - 2;
    //   if(IS_REVERSE) {
    //     WS2812FX_setPixelColor(_seg->stop - index, _seg->colors[0]);
    //   } else {
    //     WS2812FX_setPixelColor(_seg->start + index, _seg->colors[0]);
    //   }
    // }

    // _seg_rt->counter_mode_step++;
    // if(_seg_rt->counter_mode_step >= (uint16_t)((_seg_len * 2) - 2)) {
    //   _seg_rt->counter_mode_step = 0;
    //   SET_CYCLE;
    // }

    // return (_seg->speed / (_seg_len * 2));
}

/*
 * Random colored pixels running.
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_running_random(void)
{
    uint8_t size = 2 << SIZE_OPTION;
    if ((_seg_rt->counter_mode_step) % size == 0) {
        _seg_rt->aux_param =
            WS2812FX_get_random_wheel_index(_seg_rt->aux_param);
    }

    uint32_t color = WS2812FX_color_wheel(_seg_rt->aux_param);

    return WS2812FX_running(color, color);
}

/*
 * Alternating color/white pixels running.
 */
uint16_t WS2812FX_mode_running_color(void)
{
    return WS2812FX_running(_seg->colors[0], _seg->colors[1]);
}

/*
 * Alternating red/blue pixels running.
 */
uint16_t WS2812FX_mode_running_red_blue(void)
{
    return WS2812FX_running(RED, BLUE);
}

/*
 * Alternating red/green pixels running.
 */
uint16_t WS2812FX_mode_merry_christmas(void)
{
    return WS2812FX_running(RED, GREEN);
}

/*
 * Alternating orange/purple pixels running.
 */
uint16_t WS2812FX_mode_halloween(void)
{
    return WS2812FX_running(PURPLE, ORANGE);
}

/*
 * White flashes running on _color.
 */
uint16_t WS2812FX_mode_chase_flash(void)
{
    return WS2812FX_chase_flash(_seg->colors[0], WHITE);
}

/*
 * White flashes running, followed by random color.
 */
uint16_t WS2812FX_mode_chase_flash_random(void)
{
    return WS2812FX_chase_flash(WS2812FX_color_wheel(_seg_rt->aux_param),
                                WHITE);
}

/*
 * White running on rainbow.
 白色点流水效果，背景为彩虹色，才会说也跟随白色点变换花样
 */
uint16_t WS2812FX_mode_chase_rainbow(void)
{
    uint8_t color_sep = 256 / _seg_len;
    uint8_t color_index = _seg_rt->counter_mode_call & 0xFF;
    uint32_t color = WS2812FX_color_wheel(
        ((_seg_rt->counter_mode_step * color_sep) + color_index) & 0xFF);

    return WS2812FX_chase(color, WHITE, WHITE);
}

/*
 * Black running on rainbow.
 */
uint16_t WS2812FX_mode_chase_blackout_rainbow(void)
{
    uint8_t color_sep = 256 / _seg_len;
    uint8_t color_index = _seg_rt->counter_mode_call & 0xFF;
    uint32_t color = WS2812FX_color_wheel(
        ((_seg_rt->counter_mode_step * color_sep) + color_index) & 0xFF);

    return WS2812FX_chase(color, BLACK, BLACK);
}

/*
 * White running followed by random color.
 */
uint16_t WS2812FX_mode_chase_random(void)
{
    if (_seg_rt->counter_mode_step == 0) {
        _seg_rt->aux_param =
            WS2812FX_get_random_wheel_index(_seg_rt->aux_param);
    }
    return WS2812FX_chase(WS2812FX_color_wheel(_seg_rt->aux_param), WHITE,
                          WHITE);
}

/*
 * Rainbow running on white.
 */
uint16_t WS2812FX_mode_chase_rainbow_white(void)
{
    uint16_t n = _seg_rt->counter_mode_step;
    uint16_t m = (_seg_rt->counter_mode_step + 1) % _seg_len;
    uint32_t color2 = WS2812FX_color_wheel(
        ((n * 256 / _seg_len) + (_seg_rt->counter_mode_call & 0xFF)) & 0xFF);
    uint32_t color3 = WS2812FX_color_wheel(
        ((m * 256 / _seg_len) + (_seg_rt->counter_mode_call & 0xFF)) & 0xFF);

    return WS2812FX_chase(WHITE, color2, color3);
}

/*
 * Bicolor chase mode
 */
uint16_t WS2812FX_mode_bicolor_chase(void)
{
    return WS2812FX_chase(_seg->colors[0], _seg->colors[1], _seg->colors[2]);
}

/*
 * White running on _color.
 */
uint16_t WS2812FX_mode_chase_color(void)
{
    return WS2812FX_chase(_seg->colors[0], WHITE, WHITE);
}

/*
 * Black running on _color.
 */
uint16_t WS2812FX_mode_chase_blackout(void)
{
    return WS2812FX_chase(_seg->colors[0], BLACK, BLACK);
}

/*
 * _color running on white.
 */
uint16_t WS2812FX_mode_chase_white(void)
{
    return WS2812FX_chase(WHITE, _seg->colors[0], _seg->colors[0]);
}

/*
 * Strobe effect with different strobe count and pause, controlled by speed.
  颜色爆闪
 */
uint16_t WS2812FX_mode_multi_strobe(void)
{
    Adafruit_NeoPixel_fill(_seg->colors[1], _seg->start, _seg_len);

    uint16_t delay = 200 + ((9 - (_seg->speed % 10)) * 100);
    uint16_t count = 2 * ((_seg->speed / 100) + 1);
    if (_seg_rt->counter_mode_step < count) {
        if ((_seg_rt->counter_mode_step & 1) == 0) {
            Adafruit_NeoPixel_fill(_seg->colors[0], _seg->start, _seg_len);
            delay = 20;
        } else {
            delay = 50;
        }
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % (count + 1);
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    return delay;
}
#endif

/*
 * Blinks one LED at a time.
 * Inspired by www.tweaking4all.com/hardware/arduino/arduino-led-strip-effects/
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_sparkle(void)
{
    return WS2812FX_sparkle(_seg->colors[1], _seg->colors[0]);
}

/*
 * Lights all LEDs in the color. Flashes white pixels randomly.
 * Inspired by www.tweaking4all.com/hardware/arduino/arduino-led-strip-effects/
 */
uint16_t WS2812FX_mode_flash_sparkle(void)
{
    return WS2812FX_sparkle(_seg->colors[0], WHITE);
}

/*
 * Like flash sparkle. With more flash.
 * Inspired by www.tweaking4all.com/hardware/arduino/arduino-led-strip-effects/
 */
uint16_t WS2812FX_mode_hyper_sparkle(void)
{
    Adafruit_NeoPixel_fill(_seg->colors[0], _seg->start, _seg_len);

    uint8_t size = 1 << SIZE_OPTION;
    for (uint8_t i = 0; i < 8; i++) {
        Adafruit_NeoPixel_fill(
            WHITE, _seg->start + WS2812FX_random16_lim(_seg_len - size), size);
    }

    SET_CYCLE;
    return (_seg->speed / 32);
}

/*
 * Blink several LEDs on, fading out.
 */
uint16_t WS2812FX_mode_twinkle_fade(void)
{
    return WS2812FX_twinkle_fade(_seg->colors[0]);
}

/*
 * Blink several LEDs in random colors on, fading out.
 */
uint16_t WS2812FX_mode_twinkle_fade_random(void)
{
    return WS2812FX_twinkle_fade(WS2812FX_color_wheel(WS2812FX_random8()));
}

// 所有LED当前颜色淡出，弹出最终颜色为_seg->colors[1]
uint16_t WS2812FX_mode_fade_single(void)
{

    WS2812FX_fade_out();
    return (_seg->speed / 8);
}

/*
 * Blink several LEDs on, reset, repeat.
 * Inspired by www.tweaking4all.com/hardware/arduino/arduino-led-strip-effects/
 */
uint16_t WS2812FX_mode_twinkle(void)
{
    return WS2812FX_twinkle(_seg->colors[0], _seg->colors[1]);
}

/*
 * Blink several LEDs in random colors on, reset, repeat.
 * Inspired by www.tweaking4all.com/hardware/arduino/arduino-led-strip-effects/
 */
uint16_t WS2812FX_mode_twinkle_random(void)
{
    return WS2812FX_twinkle(WS2812FX_color_wheel(WS2812FX_random8()),
                            _seg->colors[1]);
}

/*
 * Theatre-style crawling lights with rainbow effect.
 * Inspired by the Adafruit examples.
 */
uint16_t WS2812FX_mode_theater_chase_rainbow(void)
{
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;
    uint32_t color = WS2812FX_color_wheel(_seg_rt->counter_mode_step);
    return WS2812FX_tricolor_chase(color, _seg->colors[1], _seg->colors[1]);
}
#endif

/*
 * Running lights effect with smooth sine transition.
 */
uint16_t WS2812FX_mode_running_lights(void)
{
    uint8_t size = 1 << SIZE_OPTION;
    uint8_t param;
    param = _seg_len;
    if (_seg_len > 64) {
        param = 64;
    }

    uint8_t sineIncr = max(1, (256 / param) * size);
    for (uint16_t i = 0; i < _seg_len; i++) {
        int lum = (int)Adafruit_NeoPixel_sine8(
            ((i + _seg_rt->counter_mode_step) * sineIncr));
        uint32_t color =
            WS2812FX_color_blend(_seg->colors[0], _seg->colors[1], lum);
        if (IS_REVERSE) {
            WS2812FX_setPixelColor(_seg->start + i, color);
        } else {
            WS2812FX_setPixelColor(_seg->stop - i, color);
        }
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % 256;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    return (_seg->speed);
}

//客制效果
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t led_scene_running_lights(void)
{
    uint8_t size = 1 << SIZE_OPTION;
    uint8_t param;
    static u8 j = 0;
    uint32_t color;
    param = _seg_len;
    if (_seg_len > 64) {
        param = 64;
    }

    uint8_t sineIncr = max(1, (256 / param) * size);

    for (uint16_t i = 0; i < _seg_len; i++) {
        int lum = (int)Adafruit_NeoPixel_sine8(
            ((i + _seg_rt->counter_mode_step) * sineIncr));
        color = WS2812FX_color_blend(_seg->colors[0], _seg->colors[1], lum);
    }

    if (IS_REVERSE) {
        WS2812FX_setPixelColor(_seg->start + j, color);
    } else {
        WS2812FX_setPixelColor(_seg->stop - j, color);
    }

    if (j < _seg_len) {
        j++;

    } else {
        j = 0;
    }
    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) % 256;
    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;
    return (_seg->speed);
}
#endif

/*
 * Tricolor chase mode
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_tricolor_chase(void)
{
    return WS2812FX_tricolor_chase(_seg->colors[0], _seg->colors[1],
                                   _seg->colors[2]);
}

/*
 * Alternating white/red/black pixels running.
 */
uint16_t WS2812FX_mode_circus_combustus(void)
{
    return WS2812FX_tricolor_chase(RED, WHITE, BLACK);
}

/*
 * Theatre-style crawling lights.
 * Inspired by the Adafruit examples.
 */
uint16_t WS2812FX_mode_theater_chase(void)
{
    return WS2812FX_tricolor_chase(_seg->colors[0], _seg->colors[1],
                                   _seg->colors[1]);
}
#endif

/*
 * Cycles a rainbow over the entire string of LEDs.
 彩虹渐变颜色流水效果
 */
uint16_t WS2812FX_mode_rainbow_cycle(void)
{
    for (uint16_t i = 0; i < _seg_len; i++) {
        uint32_t color = WS2812FX_color_wheel(
            ((i * 256 / _seg_len) + _seg_rt->counter_mode_step) & 0xFF);
        WS2812FX_setPixelColor(_seg->stop - i, color);
    }

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;

    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    return (_seg->speed / 256);
}

/*
 * Cycles all LEDs at once through a rainbow.
 整体渐变
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_rainbow(void)
{
    uint32_t color = WS2812FX_color_wheel(_seg_rt->counter_mode_step);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    _seg_rt->counter_mode_step = (_seg_rt->counter_mode_step + 1) & 0xFF;

    if (_seg_rt->counter_mode_step == 0)
        SET_CYCLE;

    return (_seg->speed / 10);
}

/*
 * Runs a block of pixels back and forth.
 来回运动像素块
 */
uint16_t WS2812FX_mode_scan(void)
{
    return WS2812FX_scan(_seg->colors[0], _seg->colors[1], false);
}

/*
 * Runs two blocks of pixels back and forth in opposite directions.
 */
uint16_t WS2812FX_mode_dual_scan(void)
{
    return WS2812FX_scan(_seg->colors[0], _seg->colors[1], true);
}

/*
 * Fades the LEDs between two colors
 */
uint16_t WS2812FX_mode_fade(void)
{
    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 0 -> 255 -> 0

    uint32_t color =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    _seg_rt->counter_mode_step += 4;
    if (_seg_rt->counter_mode_step > 511) {
        _seg_rt->counter_mode_step = 0;
        SET_CYCLE;
    }
    return (_seg->speed / 128);
}
#endif

/*
 * Does the "standby-breathing" of well known i-Devices. Fixed Speed.
 * Use mode "fade" if you like to have something similar with a different speed.
 * _seg->colors[1]，和_seg->colors[0]渐变，若_seg->colors[1]为很色就是呼吸功能
 * lum最小值决定两种颜色混合最小比例。典型值15，若为红色呼吸，LED最暗到15
 */
uint16_t WS2812FX_mode_breath(void)
{
    int lum = _seg_rt->counter_mode_step;
    if (lum > 255)
        lum = 511 - lum; // lum = 15 -> 255 -> 15

    // uint16_t delay;
    // if(lum == 15) delay = 970; // 970 pause before each breath
    // else if(lum <=  25) delay = 38; // 19
    // else if(lum <=  50) delay = 36; // 18
    // else if(lum <=  75) delay = 28; // 14
    // else if(lum <= 100) delay = 20; // 10
    // else if(lum <= 125) delay = 14; // 7
    // else if(lum <= 150) delay = 11; // 5
    // else delay = 10; // 4

    uint32_t color =
        WS2812FX_color_blend(_seg->colors[1], _seg->colors[0], lum);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);
    if (_seg_rt->counter_mode_step < 35) {
        _seg_rt->counter_mode_step += 1;
    } else
        _seg_rt->counter_mode_step += 2; //不能修改+2，否则呼吸有明显的不流畅
    if (_seg_rt->counter_mode_step > (512 - 5)) {
        _seg_rt->counter_mode_step = 5;
        SET_CYCLE;
    }
    return _seg->speed;
}

uint16_t WS2812FX_mutil_breath(void)
{
    u8 i = 0;

    int lum = _seg_rt->counter_mode_step;
    // if(lum < 512){

    if (lum > 255)
        lum = 511 - lum; // lum = 5 -> 255 -> 5
    // }else {
    //   lum = 5;
    // }

    //  开始颜色 ，转去的颜色
    // uint32_t color =  WS2812FX_color_blend(_seg->colors[_seg_rt->aux_param ],0, lum);
    uint32_t color =
        WS2812FX_color_blend(0, _seg->colors[_seg_rt->aux_param], lum);
    // printf("color=%04x",color);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);

    if (_seg_rt->counter_mode_step < 50) {
        _seg_rt->counter_mode_step += 1;
        i = 0;
    } else if (_seg_rt->counter_mode_step > (512 - 50)) {

        _seg_rt->counter_mode_step += 1;
        i = 0;
    } else {

        i = 1;
        _seg_rt->counter_mode_step += 1; //不能修改+2，否则呼吸有明显的不流畅
    }

    // if(_seg_rt->counter_mode_step > (512-5) + 20) {
    if (_seg_rt->counter_mode_step > (512 - 5)) {
        _seg_rt->counter_mode_step = 5;
        _seg_rt->aux_param++;
        if (_seg_rt->aux_param == 7)
            _seg_rt->aux_param = 0;
        SET_CYCLE;
    }

    if (i) {
        return _seg->speed;
    } else {
        return (_seg->speed * 3 / 2);
    }
}

/*
 * Lights every LED in a random color. Changes all LED at the same time
 * to new random colors.
 * 每次以随机颜色变换所有LED
 */
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t WS2812FX_mode_multi_dynamic(void)
{
    for (uint16_t i = _seg->start; i <= _seg->stop; i++) {
        WS2812FX_setPixelColor(i, WS2812FX_color_wheel(WS2812FX_random8()));
    }
    SET_CYCLE;
    return _seg->speed;
}

/*
 * Lights all LEDs in one random color up. Then switches them
 * to the next random color.
 * 彩虹跳变
 */
uint16_t WS2812FX_mode_random_color(void)
{
    _seg_rt->aux_param = WS2812FX_get_random_wheel_index(
        _seg_rt->aux_param); // aux_param will store our random color wheel index
    uint32_t color = WS2812FX_color_wheel(_seg_rt->aux_param);
    Adafruit_NeoPixel_fill(color, _seg->start, _seg_len);
    SET_CYCLE;
    return _seg->speed;
}

/*
 * Lights every LED in a random color. Changes one random LED after the other
 * to another random color.
 * 以随机颜色点亮每个LED。依次更改一个随机LED
 * 另一种随机颜色。
 */
uint16_t WS2812FX_mode_single_dynamic(void)
{
    if (_seg_rt->counter_mode_call == 0) {
        for (uint16_t i = _seg->start; i <= _seg->stop; i++) {
            WS2812FX_setPixelColor(i, WS2812FX_color_wheel(WS2812FX_random8()));
        }
    }

    WS2812FX_setPixelColor(_seg->start + WS2812FX_random16_lim(_seg_len),
                           WS2812FX_color_wheel(WS2812FX_random8()));
    SET_CYCLE;
    return _seg->speed;
}

/*
 * Turns all LEDs after each other to a random color.
 * Then starts over with another color.
 * 彩虹随机颜色依次流水
 */
uint16_t WS2812FX_mode_color_wipe_random(void)
{
    if (_seg_rt->counter_mode_step % _seg_len ==
        0) { // aux_param will store our random color wheel index
        _seg_rt->aux_param =
            WS2812FX_get_random_wheel_index(_seg_rt->aux_param);
    }
    uint32_t color = WS2812FX_color_wheel(_seg_rt->aux_param);
    return WS2812FX_color_wipe(color, color, false) * 2;
}

/*
 * Random color introduced alternating from start and end of strip.
 彩虹颜色往返流水，每次到达起点/终点，变换颜色
 */
uint16_t WS2812FX_mode_color_sweep_random(void)
{
    if (_seg_rt->counter_mode_step % _seg_len ==
        0) { // aux_param will store our random color wheel index
        _seg_rt->aux_param =
            WS2812FX_get_random_wheel_index(_seg_rt->aux_param);
    }
    uint32_t color = WS2812FX_color_wheel(_seg_rt->aux_param);
    return WS2812FX_color_wipe(color, color, true) * 2;
}

/*
 * Lights all LEDs one after another.
 */
uint16_t WS2812FX_mode_color_wipe(void)
{
    return WS2812FX_color_wipe(_seg->colors[0], _seg->colors[1], false);
}

uint16_t WS2812FX_mode_color_wipe_inv(void)
{
    return WS2812FX_color_wipe(_seg->colors[1], _seg->colors[0], false);
}

uint16_t WS2812FX_mode_color_wipe_rev(void)
{
    return WS2812FX_color_wipe(_seg->colors[0], _seg->colors[1], true);
}

uint16_t WS2812FX_mode_color_wipe_rev_inv(void)
{
    return WS2812FX_color_wipe(_seg->colors[1], _seg->colors[0], true);
}

/*
 * Normal blinking. 50% on/off time.
 */
uint16_t WS2812FX_mode_blink(void)
{
    return WS2812FX_blink(_seg->colors[0], _seg->colors[1], false);
}

/*
 * Classic Blink effect. Cycling through the rainbow.
 彩虹颜色和_seg->colors[1]交替闪烁，彩虹颜色一直在变换
 */
uint16_t WS2812FX_mode_blink_rainbow(void)
{
    return WS2812FX_blink(
        WS2812FX_color_wheel(_seg_rt->counter_mode_call & 0xFF),
        _seg->colors[1], false);
}

/*
 * Classic Strobe effect.
 两个颜色爆闪，_seg->colors[1]下突然爆闪一下_seg->colors[0]，
_seg->colors[0]时间很多眼睛都没察觉
 */
uint16_t WS2812FX_mode_strobe(void)
{
    return WS2812FX_blink(_seg->colors[0], _seg->colors[1], true);
}

/*
 * Classic Strobe effect. Cycling through the rainbow.
 彩虹色爆闪
 */
uint16_t WS2812FX_mode_strobe_rainbow(void)
{
    return WS2812FX_blink(
        WS2812FX_color_wheel(_seg_rt->counter_mode_call & 0xFF),
        _seg->colors[1], true);
}
#endif

/*
 * No blinking. Just plain old static light.
 */
uint16_t WS2812FX_mode_static(void)
{
    /* 渐变到其他静态颜色*/
    // _seg->colors[1] = _seg->colors[0];
    // WS2812FX_fade_out();
    // WS2812FX_fade_out_targetColor(_seg->colors[0]);
    Adafruit_NeoPixel_fill(_seg->colors[0], _seg->start, _seg_len);
    SET_CYCLE;
    return _seg->speed;
}

// 提示效果,白光闪烁
/* 当前未调度，保留备用；需要时移除本块 #if 0 并确认调用入口、段长/依赖已满足。 */
#if 0
uint16_t white_tips(void)
{
    if (_seg_rt->counter_mode_step) {
        Adafruit_NeoPixel_fill(GRAY, _seg->start, _seg_len);
    } else {
        Adafruit_NeoPixel_fill(0, _seg->start, _seg_len);
    }
    _seg_rt->counter_mode_step = !_seg_rt->counter_mode_step;
    _seg_rt->aux_param++;
    if (_seg_rt->aux_param > 3) {
        extern void read_flash_device_status_init(void);
        read_flash_device_status_init();
        set_fc_effect();
    }
    return (300);
}
#endif

uint16_t multi_superposition(void)
{
    int j;
    int w = 0, r = 0, g = 0, c = 0, b = 0; //必须初始化
    int bf_w = 0, bf_r = 0, bf_g = 0, bf_b = 0;
    static uint8_t ranks_n = 0; //记录已经堆积的高度
    static uint8_t full_screen = 0;
    static uint8_t before_color = 0;
    w = (_seg->colors[_seg_rt->aux_param3] >> 24) & 0xff;
    r = (_seg->colors[_seg_rt->aux_param3] >> 16) & 0xff;
    g = (_seg->colors[_seg_rt->aux_param3] >> 8) & 0xff;
    b = _seg->colors[_seg_rt->aux_param3] & 0xff;

    if (_seg_rt->aux_param == 0) {
        bf_w = 0;
        bf_r = 0;
        bf_g = 0;
        bf_b = 0;
        before_color = 0;
    } else {
        if (_seg_rt->aux_param3 == 0) {
            before_color = _seg->c_n - 1;
        } else {
            before_color = _seg_rt->aux_param3 - 1;
        }

        bf_w = (_seg->colors[before_color] >> 24) & 0xff;
        bf_r = (_seg->colors[before_color] >> 16) & 0xff;
        bf_g = (_seg->colors[before_color] >> 8) & 0xff;
        bf_b = _seg->colors[before_color] & 0xff;
    }

    if (IS_REVERSE) //反向
    {

        for (j = 0; j < _seg_len; j++) //行
        {

            if (j < _seg_rt->counter_mode_step)
                seg_set_pixel_rgbw((uint16_t)(_seg_len - j - 1), bf_r, bf_g,
                                   bf_b, bf_w);
            else if (j == _seg_rt->counter_mode_step)
                seg_set_pixel_rgbw((uint16_t)(_seg_len - j - 1), r, g, b, w);
        }
        _seg_rt->counter_mode_step++;
        if (_seg_rt->counter_mode_step >= (_seg_len - ranks_n)) {

            // if(full_screen)
            // {
            //   ranks_n=0;
            //   full_screen=0;
            //   Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);  //逐个灭

            // }
            ranks_n++;
            if (ranks_n >= _seg_len) {
                ranks_n = 0;
                _seg_rt->aux_param = 1;
                Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->aux_param3],
                                       _seg->start, _seg_len);

                // full_screen=1;
                _seg_rt->aux_param3++;
                _seg_rt->aux_param3 %= _seg->c_n;
            }
            _seg_rt->counter_mode_step = 0;
        }

    } else {
        //实现跑动
        for (j = 0; j < _seg_len; j++) {

            if (j < _seg_rt->counter_mode_step)
                seg_set_pixel_rgbw((uint16_t)j, bf_r, bf_g, bf_b, bf_w);
            else if (j == _seg_rt->counter_mode_step)
                seg_set_pixel_rgbw((uint16_t)j, r, g, b, w);
        }
        _seg_rt->counter_mode_step++;
        if (_seg_rt->counter_mode_step >= (_seg_len - ranks_n)) {

            // if(full_screen)
            // {
            //   ranks_n=0;
            //   full_screen=0;
            //   Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);  //逐个灭

            // }
            ranks_n++;
            if (ranks_n >= _seg_len) //实现堆积
            {
                ranks_n = 0;
                // full_screen=1;
                _seg_rt->aux_param = 1;
                Adafruit_NeoPixel_fill(_seg->colors[_seg_rt->aux_param3],
                                       _seg->start, _seg_len);

                _seg_rt->aux_param3++;
                _seg_rt->aux_param3 %= _seg->c_n;
            }
            _seg_rt->counter_mode_step = 0;
        }
    }

    return (_seg->speed / 4);
}

extern void self_fade_out();
uint16_t double_bounce_flow(void)
{

    self_fade_out();
    if (_seg_rt->counter_mode_step < (_seg_len / 2 + 1)) {

        //出
        WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step,
                               _seg->colors[_seg_rt->aux_param]);
        WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                               _seg->colors[_seg_rt->aux_param]);

    } else {

        //回

        uint16_t index = (_seg_len)-_seg_rt->counter_mode_step - 2;

        WS2812FX_setPixelColor(_seg->stop - index,
                               _seg->colors[_seg_rt->aux_param]);
        WS2812FX_setPixelColor(_seg->start + index,
                               _seg->colors[_seg_rt->aux_param]);
    }

    _seg_rt->counter_mode_step++;

    if (_seg_rt->counter_mode_step >= (uint16_t)((_seg_len)-2)) {

        _seg_rt->counter_mode_step = 0;

        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;

        SET_CYCLE;
    }

    return (_seg->speed / 2);
}

uint16_t fu_double_bounce_flow(void)
{

    self_fade_out();
    if (_seg_rt->counter_mode_step < _seg_len / 2) {

        //出
        WS2812FX_setPixelColor(_seg->stop - _seg_rt->counter_mode_step,
                               _seg->colors[_seg_rt->aux_param]);
        WS2812FX_setPixelColor(_seg->start + _seg_rt->counter_mode_step,
                               _seg->colors[_seg_rt->aux_param]);

    } else {

        //回

        uint16_t index = (_seg_len)-_seg_rt->counter_mode_step - 2;

        WS2812FX_setPixelColor(_seg->stop - index,
                               _seg->colors[_seg_rt->aux_param]);
        WS2812FX_setPixelColor(_seg->start + index,
                               _seg->colors[_seg_rt->aux_param]);
    }

    _seg_rt->counter_mode_step++;

    if (_seg_rt->counter_mode_step >= (uint16_t)((_seg_len)-2)) {

        _seg_rt->counter_mode_step = 0;

        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;

        SET_CYCLE;
    }

    return (_seg->speed / 10);
}

uint16_t longmeteor_signle_c(void)
{

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[20] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 0,   0,   0,   0,   0,   0,   0,   0};

    int w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param] & 0xff;
    if (IS_REVERSE) //反向
    {
        WS2812FX_copyPixels(_seg->start, _seg->start + 1, _seg_len - 1);
    } else {
        WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
    }

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    if (IS_REVERSE) //反向
    {
        WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1);
    } else {
        WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
    }

    i++;
    i %= 20;
    if (i == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }

    return (_seg->speed / 2);
}

uint16_t f_longmeteor_signle_c(void)
{

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[50] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              0,   0,   0,   0,   0,   0,   0,   0,   0,   0};

    int w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param] & 0xff;
    if (IS_REVERSE) //反向
    {
        WS2812FX_copyPixels(_seg->start, _seg->start + 1, _seg_len - 1);
    } else {
        WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
    }

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    if (IS_REVERSE) //反向
    {
        WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1);
    } else {
        WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
    }

    i++;
    i %= 50;
    if (i == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }

    return (_seg->speed / 2);
}

uint8_t flash_flag = 1;
uint8_t flash_flag_1 = 1;
uint16_t longmeteor_signle_blink(void)
{

    static uint8_t buff
        [USER_WS2812_SEGMENT_1_LEN *
         4]; // 段1 颗数（USER_WS2812_SEGMENT_1_LEN）个点，每个点4个字节，
             // 需要根据实际情况调整，大小=灯数量x（RGB：3 或者 RGBW：4）

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[20] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 0,   0,   0,   0,   0,   0,   0,   0};

    int w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param] & 0xff;

    if (flash_flag == 1) { // 亮时照常推进1格
        if (IS_REVERSE)    //反向
        {
            WS2812FX_copyPixels(_seg->start, _seg->start + 1, _seg_len - 1);
        } else {
            WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
        }
    } else { // 灭时从buff中取数据再推进一格
        uint8_t *pixels1 = Adafruit_NeoPixel_getPixels();       //获取
        uint8_t bytesPerPixel = WS2812FX_getNumBytesPerPixel(); // 3=RGB, 4=RGBW

        if (IS_REVERSE) //反向
        {
            memcpy(pixels1 + (_seg->start * bytesPerPixel), &buff[1],
                   (_seg_len - 1) * bytesPerPixel);
            // memcpy(pixels1 + (_seg->start * 3), &buff[1], (_seg_len - 1) * 3);
        } else {
            memcpy(pixels1 + ((_seg->start + 1) * bytesPerPixel), &buff[0],
                   (_seg_len - 1) * bytesPerPixel);
            // memcpy(pixels1 + ((_seg->start + 1) * 3), &buff[0], (_seg_len - 1) * 3);
        }
    }

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    if (IS_REVERSE) //反向
    {
        WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1);
    } else {
        WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
    }

    { // 复制计算后的数据到buff
        memcpy(buff, Adafruit_NeoPixel_getPixels() + (_seg->start * 3),
               _seg_len * WS2812FX_getNumBytesPerPixel());
        // memcpy(buff, Adafruit_NeoPixel_getPixels() + (_seg->start * 3), _seg_len *3);
    }

    // 计算亮灭时机87
    static uint16_t flash_count = 0;
    flash_count++;
    if (flash_count == 1) // 第 1 次调用：灭
    {
        flash_flag = 0;
    } else if (flash_count == 2) // 第 2 次调用：亮
    {
        flash_flag = 1;
        flash_count = 0;
    }

    if (flash_flag == 0) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    }

    i++;
    i %= 20;
    if (i == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }
    return (_seg->speed / 2);
}

uint16_t f_longmeteor_signle_blink(void)
{

    static uint8_t buff
        [USER_WS2812_SEGMENT_2_LEN *
         4]; // 段2 颗数（USER_WS2812_SEGMENT_2_LEN）个点，每个点4个字节，
             // 需要根据实际情况调整，大小=灯数量x（RGB：3 或者 RGBW：4）

    static uint8_t i = 0;
    uint32_t r1, g1, b1, w1;
    const uint8_t rate[50] = {100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              100, 100, 100, 100, 100, 100, 100, 100, 100, 100,
                              0,   0,   0,   0,   0,   0,   0,   0,   0,   0};

    int w = (_seg->colors[_seg_rt->aux_param] >> 24) & 0xff;
    int r = (_seg->colors[_seg_rt->aux_param] >> 16) & 0xff;
    int g = (_seg->colors[_seg_rt->aux_param] >> 8) & 0xff;
    int b = _seg->colors[_seg_rt->aux_param] & 0xff;

    if (flash_flag_1 == 1) { // 亮时照常推进1格
        if (IS_REVERSE)      //反向
        {
            WS2812FX_copyPixels(_seg->start, _seg->start + 1, _seg_len - 1);
        } else {
            WS2812FX_copyPixels(_seg->start + 1, _seg->start, _seg_len - 1);
        }
    } else { // 灭时从buff中取数据再推进一格
        uint8_t *pixels1 = Adafruit_NeoPixel_getPixels();       //获取
        uint8_t bytesPerPixel = WS2812FX_getNumBytesPerPixel(); // 3=RGB, 4=RGBW

        if (IS_REVERSE) //反向
        {
            memcpy(pixels1 + (_seg->start * bytesPerPixel), &buff[1],
                   (_seg_len - 1) * bytesPerPixel);
            // memcpy(pixels + (_seg->start * 3), &buff[1], (_seg_len - 1) * 3);
        } else {
            memcpy(pixels1 + ((_seg->start + 1) * bytesPerPixel), &buff[0],
                   (_seg_len - 1) * bytesPerPixel);
            // memcpy(pixels + ((_seg->start + 1) * 3), &buff[0], (_seg_len - 1) * 3);
        }
    }

    r1 = r * rate[i] / 100;
    g1 = g * rate[i] / 100;
    b1 = b * rate[i] / 100;
    w1 = w * rate[i] / 100;

    if (IS_REVERSE) //反向
    {
        WS2812FX_setPixelColor_rgbw(_seg->stop, r1, g1, b1, w1);
    } else {
        WS2812FX_setPixelColor_rgbw(_seg->start, r1, g1, b1, w1);
    }

    { // 复制计算后的数据到buff
        memcpy(buff, Adafruit_NeoPixel_getPixels() + (_seg->start * 3),
               _seg_len * WS2812FX_getNumBytesPerPixel());
        // memcpy(buff, Adafruit_NeoPixel_getPixels() + (_seg->start * 3), _seg_len * 3);
    }

    // 计算亮灭时机
    static uint16_t flash_count = 0;
    flash_count++;
    if (flash_count == 1) // 第 1 次调用：灭
    {
        flash_flag_1 = 0;
    } else if (flash_count == 2) // 第 2 次调用：亮
    {
        flash_flag_1 = 1;
        flash_count = 0;
    }

    if (flash_flag_1 == 0) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
    }

    i++;
    i %= 50;
    if (i == 0) {
        _seg_rt->aux_param++;
        _seg_rt->aux_param %= _seg->c_n;
    }
    return (_seg->speed / 2);
}

/* ============================================================================
 * MT2110：段1（颗数由 USER_WS2812_SEGMENT_1_LEN 决定）旧 5 款频谱（仅 USER_SEG1_ANIM_ENABLE=0 回退；默认是七配色频谱动画）
 *
 * 与 2100 的区别：2100 的"音乐模式"把段1、段2 一起挂频谱；2110 把段1独立出来，
 * 旧回退时段1 固定跑这里，段2 仍然跑情景的 14 档。因此必须是**段1 专用状态** mid_anim，
 * 不能复用本文件里的 m_fs / m_fs2（那两份是段2 音乐模式在用的）。
 *
 * 款式（mid_spectrum_i，上电默认 0；由灯控命令（0x05）的段1频谱下一款（0x09）
 * 子命令切换）：
 *   0  方案一 彩虹柱（黑底，带峰值光点）
 *   1  方案二 彩虹柱（深灰底）
 *   2  方案三 三段色 蓝/绿/红（黑底）
 *   3  方案四 三段色 · 对称生长（从中点向两端）
 *   4  方案五 多段频谱（一个总能量摊成 6 段，各段权重不同）
 *
 * 数据源：主控能量帧（0x04，DATA 为 16 位大端原始能量）→ led_strip_voice.c 换算成
 *         0~20 档 → mid_music_feed()。超过 MID_MUSIC_TIMEOUT_MS 没有新帧，整段保持全黑。
 *
 * 自动轮播：整机只有一个键，且主控不改，所以每 MID_SPEC_ROTATE_MS 到点一次，
 *           但只在频谱段已经全黑时才真正换款（换款会清柱高，亮着换会看到柱子归零）。
 *           实际表现是"放歌间隙换一款"，持续播放时不会打断；整机关灯时不累计。
 * ========================================================================== */

#define MID_SPEC_BAND_NUM 6        /* 方案五：摊成几段 */
#define MID_SPEC_GRAY     0x101010 /* 方案二的深灰底色 */
#define MID_DBG_PERIOD_MS 200 /* 频谱调试打印间隔（10ms 帧计数），别每帧打 */

uint8_t mid_music_level = 0;    /* 0~20 档，0 表示没有有效能量 */
uint16_t mid_music_idle_ms = 0; /* 距上一帧能量信号的时间，10ms 递增 */
uint16_t mid_energy_adc = 0;    /* 最近一帧原始能量（每帧含0），新七配色段1 的 AGC/门限输入 */
uint16_t mid_energy_target_q10 = 0; /* 最近有效能量帧的 AGC 目标（0~1024；无有效帧=0） */
uint16_t mid_energy_agc_ref = 0;    /* 段1 AGC 参考能量（近期有效 adc 的慢/快平均；0=尚未建立） */
uint16_t mid_energy_silent_ms = 0;  /* 连续无可视能量的 10ms 计数（封顶 SEG1_ANIM_AGC_RESET_MS） */
uint8_t mid_spectrum_i = 0;     /* 当前动画索引：默认 0~6（7 配色）/ 旧回退 0~4（5 款） */
uint16_t mid_dbg_adc =
    0; /* 最近一帧原始能量值，仅调试打印用（mid_music_update 写入） */

static uint16_t mid_spec_rotate_ms = 0; /* 自动轮播计时，10ms 递增 */
static uint8_t mid_spec_rotate_pend =
    0; /* 已到切换点，但频谱段还亮着，等全黑再换 */

uint16_t mid_peak_adc =
    0; /* 自适应满格基准：最近几秒的能量峰值（MID_GAIN_ADAPTIVE 用） */

static struct
{
    u8 c_pos;    /* 当前柱高（颗） */
    u8 top_pos;  /* 峰值光点位置 */
    u8 fall_sp;  /* 回落分频计数 */
    u16 peak_sp; /* 峰值下移分频计数 */
    u16 step;    /* 彩虹颜色滚动相位 */
} mid_anim;

void mid_music_feed(uint8_t level)
{
    mid_music_level = level;
    mid_music_idle_ms = 0;
}

/**
 * @brief 段1 能量空闲/30s 自动切换索引的 10ms 计时
 * @note 旧回退：超时或档位0且柱高退到0后换款；默认：段1整段熄灭（seg1_anim_is_dark）后才换索引。
 *       整机关灯时计时清零，重新开灯从头计，避免一开机就赶上切换点。
 */
void mid_music_tick(void)
{
    if (mid_music_idle_ms < 60000)
        mid_music_idle_ms += 10;

    /* 段1 新七配色 AGC：无有效能量持续计时；连续静音或停发满重置时间后清参考，
       下次有效帧 ref=adc 从当前音量重新起步（首帧约 39% 高）。 */
    if (mid_energy_adc <= SEG1_ANIM_ADC_GATE &&
        mid_energy_silent_ms < SEG1_ANIM_AGC_RESET_MS) {
        mid_energy_silent_ms += 10u;
    }
    if (mid_music_idle_ms >= SEG1_ANIM_AGC_RESET_MS ||
        mid_energy_silent_ms >= SEG1_ANIM_AGC_RESET_MS) {
        mid_energy_agc_ref = 0;
        mid_energy_target_q10 = 0;
    }

#if MID_GAIN_ADAPTIVE
    /* 自适应基准：每 10ms 衰减一点，约 3.5s 半衰；帧率变了也不影响手感 */
    if (mid_peak_adc > MID_ADC_FLOOR)
        mid_peak_adc -= mid_peak_adc / MID_PEAK_DECAY;
#endif

    /* 整机关灯时不计时：重新开灯从 0 开始，避免一开机就赶上切换点 */
    if (fc_effect.led_on_off_flag == DEVICE_OFF &&
        fc_effect.led1_on_off_flag == DEVICE_OFF) {
        mid_spec_rotate_ms = 0;
        mid_spec_rotate_pend = 0;
        return;
    }

    if (mid_spec_rotate_ms < MID_SPEC_ROTATE_MS) {
        mid_spec_rotate_ms += 10;
        if (mid_spec_rotate_ms >= MID_SPEC_ROTATE_MS)
            mid_spec_rotate_pend = 1;
    }

    /* 只在段1 全黑时换索引：默认 段1 无能量/超时整段清空后才切；旧回退沿用原判据 */
#if USER_SEG1_ANIM_ENABLE
    if (mid_spec_rotate_pend && seg1_anim_is_dark()) {
#else
    if (mid_spec_rotate_pend &&
        (mid_music_idle_ms >= MID_MUSIC_TIMEOUT_MS ||
         (mid_music_level == 0 && mid_anim.c_pos == 0))) {
#endif
        mid_spec_rotate_pend = 0;
        mid_spec_rotate_ms = 0;
        mid_spectrum_style_next();
    }
}

/**
 * @brief 读取当前段1动画索引
 * @return 当前 mid_spectrum_i（配色索引 / 旧回退款式索引）
 */
uint8_t mid_spectrum_get_style(void)
{
    return mid_spectrum_i;
}

/**
 * @brief 段1切下一动画索引并复位切换计时
 * @note 默认按 SEG1_ANIM_SCHEME_NUM 循环配色；旧回退按 MID_SPEC_STYLE_NUM 循环款式；
 *       手动换款后清除30s计时/等待标志，避免刚选完就被自动轮播覆盖。
 */
void mid_spectrum_style_next(void)
{
    mid_spectrum_i++;
#if USER_SEG1_ANIM_ENABLE
    if (mid_spectrum_i >= SEG1_ANIM_SCHEME_NUM)
        mid_spectrum_i = 0;
#else
    if (mid_spectrum_i >= MID_SPEC_STYLE_NUM)
        mid_spectrum_i = 0;
#endif

    mid_anim.c_pos = 0;
    mid_anim.top_pos = 0;
    mid_anim.fall_sp = 0;
    mid_anim.peak_sp = 0;
    mid_anim.step = 0;

    /* 手动切索引后重新计时，避免刚选完就被自动轮播覆盖 */
    mid_spec_rotate_ms = 0;
    mid_spec_rotate_pend = 0;

#if USER_DEBUG_LOG_ENABLE
    USER_DEBUG_PRINTF("MID style=%u\n", mid_spectrum_i);
#endif
}

/* 旧回退显示长度：取段长与 MID_SPEC_BAR_LEN 的较小值（柱高映射上限），柱子按该长度映射；
   两者都对应板级 USER_WS2812_SEGMENT_1_LEN，改段长时同步；七配色频谱动画不走本函数。 */
static uint16_t mid_bar_len(void)
{
    return (_seg_len < MID_SPEC_BAR_LEN) ? _seg_len : MID_SPEC_BAR_LEN;
}

/* 能量档(0~20) → 目标柱高（颗），满格基准见 MID_SPEC_FULL_LEVEL */
static u8 mid_spec_target(void)
{
    u16 h;
    uint16_t bar = mid_bar_len();

    h = (u16)mid_music_level * bar / MID_SPEC_FULL_LEVEL;
    if (h > bar)
        h = bar;
    return (u8)h;
}

/* 柱高跟随：涨立刻跟，落每 2 帧退一格，避免抖动 */
static void mid_spec_track(u8 target)
{
    if (target >= mid_anim.c_pos) {
        mid_anim.c_pos = target;
        mid_anim.fall_sp = 0;
        return;
    }
    if (++mid_anim.fall_sp >= 2) {
        mid_anim.fall_sp = 0;
        if (mid_anim.c_pos)
            mid_anim.c_pos--;
    }
}

/* 峰值光点：只跟随最高点，按帧慢慢下移（不靠帧缓冲残留，避免悬空光点）
   柱子归零时连峰值一起归零，否则会留一颗白点浮在半空 */
static void mid_spec_peak(void)
{
    if (mid_anim.c_pos == 0) {
        mid_anim.top_pos = 0;
        mid_anim.peak_sp = 0;
        return;
    }

    if (mid_anim.c_pos > mid_anim.top_pos)
        mid_anim.top_pos = mid_anim.c_pos;

    if (mid_anim.top_pos > mid_anim.c_pos) {
        if (mid_anim.peak_sp >= 8) {
            mid_anim.peak_sp = 0;
            mid_anim.top_pos--;
        }
        mid_anim.peak_sp++;
    }
}

/* 方案一 / 方案二：彩虹柱，bg 决定底色（黑底 / 深灰底）
   注意：灰底只在"有柱子"时才铺。没有柱子还铺灰底，整段会全亮，
   看起来像"音乐停了灯全亮"，而且播放时的柱高也看不出来。 */
static void mid_spec_rainbow(u32 bg)
{
    u16 i;

    Adafruit_NeoPixel_fill(mid_anim.c_pos ? bg : BLACK, _seg->start, _seg_len);

    for (i = 0; i < mid_anim.c_pos; i++) {
        seg_set_pixel(i, WS2812FX_color_wheel(
                             (i * 256 / mid_bar_len() + mid_anim.step) & 0xFF));
    }

    /* 柱子太矮时不画白点：低能量时一颗白点浮在顶上，整段看着发白 */
    if (bg == BLACK && mid_anim.c_pos >= MID_SPEC_PEAK_MIN_H &&
        mid_anim.top_pos >= mid_anim.c_pos &&
        mid_anim.top_pos < mid_bar_len()) {
        seg_set_pixel(mid_anim.top_pos, WHITE);
    }

    mid_anim.step = (mid_anim.step + 1) & 0xFF;
}

/* 方案三 / 方案四的配色：按相对位置分蓝 → 绿 → 红三段 */
static u32 mid_spec_zone_color(u16 pos, u16 len)
{
    if ((u32)pos * 19 < (u32)len * 4)
        return BLUE;
    if ((u32)pos * 19 < (u32)len * 13)
        return GREEN;
    return RED;
}

/* 方案三：单向往上长；方案四：从中点向两端长 */
static void mid_spec_three_color(u8 symmetric)
{
    u16 i;
    u16 half;

    Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);

    if (!symmetric) {
        for (i = 0; i < mid_anim.c_pos; i++) {
            seg_set_pixel(i, mid_spec_zone_color(i, mid_bar_len()));
        }
        return;
    }

    half = mid_bar_len() / 2;
    for (i = 0; i < mid_anim.c_pos / 2; i++) {
        seg_set_pixel(half - 1 - i, mid_spec_zone_color(i * 2, mid_bar_len()));
    }
    for (i = 0; i < (mid_anim.c_pos - mid_anim.c_pos / 2); i++) {
        seg_set_pixel(half + i, mid_spec_zone_color(i * 2, mid_bar_len()));
    }
}

/* 方案五：一个总能量摊成 6 段（权重不同）。现有协议只有一个能量值，属示意实现 */
static void mid_spec_multi_band(void)
{
    static const u8 band_w[MID_SPEC_BAND_NUM] = {35, 55, 75, 100, 80, 50};
    u16 full, rem, pos, b, i, h, blen, base;

    Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);

    full = mid_bar_len() / MID_SPEC_BAND_NUM;
    rem = mid_bar_len() % MID_SPEC_BAND_NUM;
    if (full == 0)
        return; /* 段比 6 颗还短，画不了多段 */

    /* 段宽按比例分：前 rem 段各多 1 颗，段长 80 也不会在末尾留黑 */
    pos = 0;
    for (b = 0; b < MID_SPEC_BAND_NUM; b++) {
        blen = full + ((b < rem) ? 1 : 0);

        /* 先把总能量换成"这一段能到多高"，再按权重缩放。
           直接 (level*w*blen)/(MID_SPEC_FULL_LEVEL*100) 会因量化把低档全部抹成 0。 */
        base = (u16)mid_music_level * blen / MID_SPEC_FULL_LEVEL;
        h = base * band_w[b] / 100;
        if (h > blen)
            h = blen;
        if (h == 0 && mid_music_level > 0)
            h = 1; /* 有声音就至少亮一颗 */

        for (i = 0; i < h; i++) {
            seg_set_pixel(pos + i, (b < 2) ? BLUE : ((b < 4) ? GREEN : RED));
        }
        pos += blen;
    }
}

/* 频谱调试打印：能量原值 + 映射档 + 当前动画状态；当前打印语句被注释，需要时打开。
   设计上每 MID_DBG_PERIOD_MS 打一行；字段含义（方便贴日志分析）：
     adc  主控能量帧（0x04）送来的原始能量（16 位）
     lvl  换算后的 0~20 档
     st   当前款式 0~4
     tgt  本帧目标柱高（颗）
     pos  当前柱高（颗）  top 峰值点位置  stp 彩虹相位
     idle 距上一帧能量信号的 ms（>=500 即全黑）
     rot  距上次换款的秒数（计时到 30s 后等频谱段全黑才换） */
#if USER_DEBUG_LOG_ENABLE
static void mid_dbg_dump(uint8_t target)
{
    static uint16_t ms = 0;
    uint8_t *px;
    uint16_t i, n = 0, hi = 0;

    ms += 10;
    if (ms < MID_DBG_PERIOD_MS)
        return;
    ms = 0;

    /* 顺带体检整条缓冲：n = 非黑像素数，hi = 最靠后的非黑像素。
       以段1末颗为界：hi 落在段1内 -> 残留还在段1（清了没送出去）；
       hi 落在段2内 -> 残留其实在段2 */
    px = Adafruit_NeoPixel_getPixels();
    for (i = 0; i < fc_effect.led_num; i++) {
        if (px[i * 3] | px[i * 3 + 1] | px[i * 3 + 2]) {
            n++;
            hi = i;
        }
    }

    // USER_DEBUG_PRINTF("MID adc=%u lvl=%u st=%u tgt=%u pos=%u top=%u stp=%u "
    //                   "idle=%u rot=%u n=%u hi=%u run=%u\n",
    //                   mid_dbg_adc, mid_music_level, mid_spectrum_i, target,
    //                   mid_anim.c_pos, mid_anim.top_pos, mid_anim.step,
    //                   mid_music_idle_ms, mid_spec_rotate_ms / 1000, n, hi,
    //                   WS2812FX_isRunning());
}
#endif

/* 段1 的效果函数：没有能量信号超过 MID_MUSIC_TIMEOUT_MS（500ms）时整段全黑 */
uint16_t mid_spectrum_effect(void)
{
    u8 target;

    /* 能量帧真的停了：整段清黑 + 状态复位 */
    if (mid_music_idle_ms >= MID_MUSIC_TIMEOUT_MS) {
        Adafruit_NeoPixel_fill(BLACK, _seg->start, _seg_len);
        mid_anim.c_pos = 0;
        mid_anim.top_pos = 0;
        mid_anim.fall_sp = 0;
        mid_anim.peak_sp = 0;
#if USER_DEBUG_LOG_ENABLE
        mid_dbg_dump(0);
#endif
        WS2812FX_triggerSegment(1); /* 段1（USER_SEGMENT1_INDEX）；只刷段1，不推进段2 */
        return 10;
    }

    /* 有帧但能量为 0、或者刚停发：不清零，按回落慢慢落，避免瞬间全黑/定格 */
    if (mid_music_level == 0 || mid_music_idle_ms >= MID_HOLD_MS)
        target = 0;
    else
        target = mid_spec_target();

    mid_spec_track(target);

    switch (mid_spectrum_i) {
    case 0:
        mid_spec_rainbow(BLACK);
        break;
    case 1:
        mid_spec_rainbow(MID_SPEC_GRAY);
        break;
    case 2:
        mid_spec_three_color(0);
        break;
    case 3:
        mid_spec_three_color(1);
        break;
    case 4:
        mid_spec_multi_band();
        break;
    default:
        mid_spectrum_i = 0;
        mid_spec_rainbow(BLACK);
        break;
    }

    mid_spec_peak();

#if USER_DEBUG_LOG_ENABLE
    mid_dbg_dump(target);
#endif
    return 10;
}
