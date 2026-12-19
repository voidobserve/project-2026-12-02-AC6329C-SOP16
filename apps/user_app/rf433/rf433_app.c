
#include "event.h"
#include "rf433.h"
#include "key_driver.h"
#include "app_main.h"
#include "rf433_app.h"
#include "led_strand_effect.h"
#include "user_config.h"
#include "WS2812FX.H"
#include "one_wire.h"
#include "btstack/btstack_typedef.h"
#include "ble_trans_profile.h"
#include "btstack/le/att.h"
#include "save_flash.h"

// extern u16 T0;
// extern u16 T1;
extern u8 rf_key_val;
extern u8 Ble_Addr[6]; //蓝牙地址

u32 RF433_CODE = 0xFFFFFFFE;
u32 RF433_CODE2 = 0xFFFFFFFE;

extern sys_cb_t sys_cb;

extern void fb_rf433_key_value(uint8_t key_vv);
extern void fb_pair_state(uint8_t key_vv);

#define long_press 0x1 // 长按：键值按位或 0x01
#define hold_press 0x2 // 持续按：键值按位或 0x02

volatile u8 enable_pair = 0;
volatile u8 pair_index = 0;

/* 旧版 433 按键计数/配对实现：已由 rf433_key_event_deal() 的事件处理取代，当前
 * 无调用，仅保留作历史参考。它依赖的 T0/T1 计数已停用、rf_key_get() 已删除；
 * 若要恢复，需先补回这些依赖，或把逻辑迁到 rf433_key_event_deal()，不要只取消
 * #if 0。 */
#if 0
void rf433_handle(struct sys_event *event)
{
    u8 event_type = 0;
    u8 key_value = 0;
    T0++;   //10ms加1
    static u32 hold_cnt = 0;

    //短按
    if (T0 > 15 && T1 <= 30)
    {
        key_value = rf_key_get();
        if (key_value == 255) return;
        rf_key_val = NO_KEY;
        T0 = 0;
        T1 = 0;

        if (enable_pair == 1)
        {
            // printf("key_value = %d,%d\r\n",key_value, pair_index);
            if (key_value == pair_code && pair_index == 1)
            {
                fb_pair_state(0x12);
                RF433_CODE = sys_cb.RFAddrCode1;
                save_user_data_area3();
            }
            if (key_value == pair_code && pair_index == 2)
            {
                fb_pair_state(0x12);
                RF433_CODE2 = sys_cb.RFAddrCode1;
                save_user_data_area3();
            }
        }
        else if (sys_cb.RFAddrCode1 == RF433_CODE || sys_cb.RFAddrCode1 == RF433_CODE2)  //判断客户码
        {
            fb_rf433_key_value(key_value);
        }
    }
    else  if (T0 > 15)  //松手
    {
        T1 = 0;
        hold_cnt = 0;
        key_value = rf_key_get();
        rf_key_val = NO_KEY;  //
        // printf("clead.......................");
        save_user_data_area3();
    }
    //长按
    if (T1 > 30)  // 30*50ms = 1.5s   T150ms+1   250ms
    {
        key_value = rf_key_get();

        if (key_value == 255) return;
        rf_key_val = NO_KEY;
        T0 = 0;

        if (sys_cb.RFAddrCode1 == RF433_CODE || sys_cb.RFAddrCode1 == RF433_CODE2)  //判断客户码 原本遥控
        {
            hold_cnt++;
            if (hold_cnt == 1)
            {
                key_value = (key_value | long_press);
                fb_rf433_key_value(key_value);
            }
            else if ((hold_cnt % 5) == 0)
            {
                key_value = (key_value | hold_press);
                fb_rf433_key_value(key_value);
            }
        }
    }
}
#endif

void rf433_key_event_deal(struct sys_event *event)
{
    u8 key_event = event->u.key.event;
    u8 key_value = event->u.key.value;

    if (event->u.key.type != KEY_DRIVER_TYPE_RF433)
        return; // 只处理 433 按键事件

    /* 配对窗口：命中配对键后写入当前槽（RF433_CODE / RF433_CODE2），上报配对
     * 成功（0x05 0x12），再轮换槽位；save_user_data_area3() 只置延迟落盘计数，
     * 两个配对码由 save_flash.c 独立存 VM key 45（升级默认覆盖不写配对区）。 */
    if (enable_pair) {
        if (key_value == RF_PAIR_KEY_VALUE) {
            if (pair_index == 1) {
                fb_pair_state(0x12);
                RF433_CODE = sys_cb.RFAddrCode1;
                save_user_data_area3();
            } else if (pair_index == 2) {
                fb_pair_state(0x12);
                RF433_CODE2 = sys_cb.RFAddrCode1;
                save_user_data_area3();
            } else {
                return;
            }
            enable_pair = 0;                        /* 一个窗口只配一个遥控 */
            pair_index = (pair_index == 1) ? 2 : 1; /* 下一次进入配对（0x05 0x11）写另一个槽 */
        }
        return; // 对码时不响应其他按键
    }

    if (key_value == RF_PAIR_KEY_VALUE)
        return; // 内部配对事件值不当普通键上报

    if (key_event == KEY_EVENT_CLICK) { // 短按
        if (sys_cb.RFAddrCode1 == RF433_CODE ||
            sys_cb.RFAddrCode1 == RF433_CODE2) // 判断客户码
        {
            fb_rf433_key_value(key_value);
        }
    } else if (key_event == KEY_EVENT_LONG) { // 长按
        if (sys_cb.RFAddrCode1 == RF433_CODE ||
            sys_cb.RFAddrCode1 == RF433_CODE2) // 判断客户码 原本遥控
        {
            fb_rf433_key_value(key_value | long_press);
        }
    } else if (key_event == KEY_EVENT_HOLD) { // 持续按
        if (sys_cb.RFAddrCode1 == RF433_CODE ||
            sys_cb.RFAddrCode1 == RF433_CODE2) // 判断客户码 原本遥控
        {
            fb_rf433_key_value(key_value | hold_press);
        }
    }
}
