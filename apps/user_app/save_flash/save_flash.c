#include "app_config.h"
#include "system/includes.h"
#include "syscfg_id.h"
#include "save_flash.h"
#include "rf433.h"

#define CFG_USER_LED_LEDGTH_DATA 3

extern sys_cb_t sys_cb;
extern u32 RF433_CODE;
extern u32 RF433_CODE2;

u8 ble_state = 1; // 默认开启BLE模块

static void user_cfg_migrate(void); /* 升级后的默认值迁移，见文件后半段 */
static int
save_user_data_area3_now(void); /* 立即写一次区域3（迁移/首次上电用） */

/*******************************************************************************************************
**函数名：上电读取FLASH里保存的指令数据
**输  出：
**输  入：读取CFG_USER_COMMAND_BUF_DATA里保存的最后一条接收到的指令，
**描  述：读取CFG_USER_LED_LEDGTH_DATA里保存的第一次上电标志，灯带长度，顺序是：：第1字节：第一次上电标志位，第2、3字节：灯带长度
**说  明：
**版  本：
**修改日期：
*******************************************************************************************************/
void read_flash_device_status_init(void)
{
#if 1
    int res;
    save_flash_t save_flash3;

    memset((u8 *)&save_flash3, 0, sizeof(save_flash_t));
    save_flash3.rf433_code = 0xFFFFFFFE;
    save_flash3.rf433_code2 = 0xFFFFFFFE;

    res = syscfg_read(CFG_USER_LED_LEDGTH_DATA, (u8 *)(&save_flash3),
                      sizeof(save_flash_t));

    if (res != (int)sizeof(save_flash_t) ||
        save_flash3.header != HEADER_VALUE) // 第一次上电/数据不完整
    {
        fc_data_init();
        ble_state = 1; // 默认开启BLE模块

        RF433_CODE = save_flash3.rf433_code;
        RF433_CODE2 = save_flash3.rf433_code2;
        save_user_data_area3_now(); // 立即落 header：避免迁移提前返回时 VM 一直无效
    } else {
        USER_DEBUG_PRINTF("\n flash_size=%d", sizeof(fc_effect_t));
        memcpy((u8 *)(&fc_effect), (u8 *)(&save_flash3.fc_save),
               sizeof(fc_effect_t));

        ble_state = save_flash3.ble_state;
        RF433_CODE = save_flash3.rf433_code;
        RF433_CODE2 = save_flash3.rf433_code2;
    }
    USER_DEBUG_PRINTF("vm read rgbw on_off: l%d , n%d\n",
                      save_flash3.fc_save.last_rgbw_on_off_flag,
                      save_flash3.fc_save.rgbw_on_off_flag);
    USER_DEBUG_PRINTF("vm read led  on_off: l%d , n%d\n",
                      save_flash3.fc_save.last_led_on_off_flag,
                      save_flash3.fc_save.led_on_off_flag);
    USER_DEBUG_PRINTF("vm read led1 on_off: l%d , n%d\n",
                      save_flash3.fc_save.last_led1_on_off_flag,
                      save_flash3.fc_save.led1_on_off_flag);

    /* 仅调试强制重配时清配对码；开 USER_DEBUG_LOG_ENABLE 不会清（否则重启就要重配） */
#if USER_RF433_FORCE_REPAIR_ON_BOOT
    RF433_CODE = 0xFFFF;
    RF433_CODE2 = 0xFFFF;
#endif
#endif

    /* 升级会保留 VM，这里按版本号把"新固件的默认值"补上（配对码不动） */
    user_cfg_migrate();

    /* 升级会保留VM区，恢复出来的灯点数是旧固件写的（短边 28/30 颗时为 113/115），
       这里按当前固件的物理灯数（162 = 1+77+84）重新固定，避免 numLEDs 与当前配置不一致 */
    fc_led_num_fix();
}

/* ============================================================================
 * 升级后的默认值迁移
 *
 * 为什么需要：无线升级会保留 VM（support_vm_data_keep = 1），新固件读到的还是
 * 上一版存的情景/亮度/开关记忆。想"升级后换一套默认值"，只能靠自己迁移。
 *
 * 三条约束：
 *   1) 版本号单独一个 key，不动 HEADER_VALUE（那个是结构门闩，一动配对码全丢）；
 *   2) 先写内容、最后写版本号：中间断电只会重跑一遍，不会"以为迁移过了"；
 *   3) 不碰 rf433_code / rf433_code2 / ble_state，客户最烦重新配对。
 * ============================================================================ */
static void user_cfg_migrate(void)
{
    uint16_t cur = USER_CFG_VER;
    uint16_t ver = 0;

    if (syscfg_read(CFG_USER_CFG_VER, (uint8_t *)&ver, sizeof(ver)) < 0) {
        ver = 0; /* 读不到 = 全新设备 / VM 被清过 */
    }

    if (ver == USER_CFG_VER) {
        return; /* 常态：一次比较就返回 */
    }

    if (ver < 0x0200) /* 2100 及更早 -> 2110 */
    {
        /* 只改"内容"默认值；开/关标志是主控下发的运行态，不在这里动 */
        fc_effect.color_i = 12; /* 出厂情景：音乐快捷入口 */
        fc_effect.b = USER_BRIGHTNESS_MAX;
        fc_effect.static_mode_brightness = 8;
        fc_effect.dream_scene.speed = 100;
        fc_effect.music.m = 8;
        fc_effect.music.s = 100;

        /* 开关"记忆"（主控开机时会按它恢复），不是当前开关 */
        fc_effect.last_rgbw_on_off_flag = DEVICE_ON;
        fc_effect.last_led_on_off_flag = DEVICE_ON;
        fc_effect.last_led1_on_off_flag = DEVICE_ON;

        mid_spectrum_i = 0; /* 频谱款每次上电从 0 开始 */

        /* 蓝牙名：写进 VM，下次上电由 cfg_file_parse() 读走（本次仍是旧名） */
        syscfg_write(CFG_BT_NAME, (uint8_t *)USER_CFG_BT_NAME,
                     sizeof(USER_CFG_BT_NAME) - 1);
    }

    if (save_user_data_area3_now() != (int)sizeof(save_flash_t))
        return; /* 内容没写成功就不写版本号，下次上电重跑迁移 */
    syscfg_write(CFG_USER_CFG_VER, (uint8_t *)&cur,
                 sizeof(cur)); /* 最后写版本 */
}

// 把用户数据写到区域3
#if 0
void save_user_data_area3(void)
{
   // printf("\n save_user_data_area3");
    save_flash_t save_data;
    save_data.header = 0x55;
    save_data.ble_state = ble_state;
    save_data.rf433_code = RF433_CODE;
    save_data.rf433_code2 = RF433_CODE2;
    memcpy((u8*)(&save_data.fc_save) , (u8*)(&fc_effect), sizeof(fc_effect_t));
    syscfg_write(CFG_USER_LED_LEDGTH_DATA, (u8 *)(&save_data), sizeof(save_flash_t));

}
#else

// static uint32_t save_user_data_area3_timeout_p100ms_count = 0;  // 写FLASH超时自动保存计数
static uint32_t save_user_data_area3_timeout_p10ms_count =
    0; // 写FLASH超时自动保存计数

static int save_user_data_area3_now(void)
{
    save_flash_t save_data;
    int ret;
    USER_DEBUG_PRINTF("%s %d\n", __FUNCTION__, __LINE__);

    save_data.header = HEADER_VALUE;
    save_data.ble_state = ble_state;
    save_data.rf433_code = RF433_CODE;
    save_data.rf433_code2 = RF433_CODE2;
    memcpy((u8 *)(&save_data.fc_save), (u8 *)(&fc_effect), sizeof(fc_effect_t));
    ret = syscfg_write(CFG_USER_LED_LEDGTH_DATA, (u8 *)(&save_data),
                       sizeof(save_flash_t));
    USER_DEBUG_PRINTF("rgbw on_off: l%d , n%d\n",
                      save_data.fc_save.last_rgbw_on_off_flag,
                      save_data.fc_save.rgbw_on_off_flag);
    USER_DEBUG_PRINTF("led  on_off: l%d , n%d\n",
                      save_data.fc_save.last_led_on_off_flag,
                      save_data.fc_save.led_on_off_flag);
    USER_DEBUG_PRINTF("led1 on_off: l%d , n%d\n",
                      save_data.fc_save.last_led1_on_off_flag,
                      save_data.fc_save.led1_on_off_flag);
    return ret;
}

void save_user_data_area3(void)
{
    // save_user_data_area3_timeout_p100ms_count = 30;
    save_user_data_area3_timeout_p10ms_count = 30;
}

void save_user_data_area3_deal(void)
{
    // if (save_user_data_area3_timeout_p100ms_count && --save_user_data_area3_timeout_p100ms_count == 0)
    if (save_user_data_area3_timeout_p10ms_count &&
        --save_user_data_area3_timeout_p10ms_count == 0) {
        USER_DEBUG_PRINTF("%s\n", __func__);
        if (save_user_data_area3_now() != (int)sizeof(save_flash_t))
            USER_DEBUG_PRINTF("save area3 failed\n");
    }
}
#endif

void read_user_data_area3(void)
{
}
