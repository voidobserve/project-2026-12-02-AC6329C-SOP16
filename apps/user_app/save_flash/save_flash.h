
#ifndef save_flash_h
#define save_flash_h
#include "led_strand_effect.h"
#include "user_config.h"

typedef enum
{
    FRIST_BYTE,    //第一次上电标志
    LED_LEDGTH_MS, //灯带长度高8位
    LED_LEDGTH_LS, //灯带长度低8位
} FLASH_BYTE_FLAG;

/*
 * 升级默认覆盖与 433 配对码分三块存：
 *   - 用户状态 key 3（save_flash_t，新布局不包含配对码）；
 *   - 433 配对码 key 45（user_pair_store_t，升级默认覆盖不写）；
 *   - 升级戳 key 44（user_upgrade_stamp_t，最后写，见 save_flash.c）。
 *
 * 旧版把两个配对码放在 save_flash_t 末尾（header 0xAA 的旧布局）；
 * legacy_save_flash_t 只用于从旧版一次性读取配对码，后续不要跟着
 * 新布局改它，也不要把它当新状态的读取类型。
 */
#define LEGACY_HEADER_VALUE 0xAA
#define HEADER_VALUE                                                           \
    (0xAB) /* 新用户状态布局：不再含配对码；改它只重置用户状态，不清配对区 */

#define USER_PAIR_STORE_MAGIC 0x50414952u /* "PAIR" */
#define USER_PAIR_STORE_VERSION 1
#define USER_UPGRADE_STAMP_MAGIC 0x53544D50u /* "STMP" */

#pragma pack(1)
typedef struct
{
    unsigned char header; // 新布局 header = HEADER_VALUE
    fc_effect_t fc_save;
    int8_t ble_state;
} save_flash_t;

typedef struct
{
    unsigned char header; // 旧布局 header = LEGACY_HEADER_VALUE
    fc_effect_t fc_save;
    int8_t ble_state;
    u32 rf433_code;
    u32 rf433_code2;
} legacy_save_flash_t;

typedef struct
{
    u32 magic;
    u8 version;
    u8 reserved[3];
    u32 rf433_code;
    u32 rf433_code2;
} user_pair_store_t;

typedef struct
{
    u32 magic;
    u16 product_id;
    u16 schema_ver;
    char build_stamp[USER_CFG_BUILD_STAMP_LEN];
} user_upgrade_stamp_t;
#pragma pack()

void save_user_data_area3(void);
void save_user_data_area3_deal(void);

#endif
