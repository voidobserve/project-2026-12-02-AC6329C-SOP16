#ifndef save_flash_h
#define save_flash_h

#include <stdint.h>
#include "led_strand_effect.h"
#include "user_config.h"

/*
 * 升级默认覆盖与 433 配对码分三块存：
 *   - 用户状态：VM key CFG_USER_LED_LEDGTH_DATA（3），save_flash_t，新布局不含配对码；
 *   - 433 配对码：VM key CFG_USER_CFG_PAIR（45），user_pair_store_t，升级默认覆盖不写；
 *   - 升级戳：VM key CFG_USER_CFG_STAMP（44），user_upgrade_stamp_t，最后写（见 save_flash.c）。
 *
 * 旧版把两个配对码放在 save_flash_t 末尾（header 0xAA 的旧布局）；
 * legacy_save_flash_t 只用于从旧版一次性读取配对码并做默认覆盖迁移，
 * 后续不要跟着新布局改它，也不要把它当新状态的读取类型。
 */
#define LEGACY_HEADER_VALUE 0xAA /* 旧布局 header：识别旧数据并迁移配对码 */
#define HEADER_VALUE                                                           \
    (0xAB) /* 新用户状态布局：不再含配对码；改它只重置用户状态，不清配对区 */

#define USER_PAIR_STORE_MAGIC 0x50414952u /* "PAIR" */
#define USER_PAIR_STORE_VERSION 1 /* 配对区结构版本；不匹配则视为无效 */
#define USER_UPGRADE_STAMP_MAGIC 0x53544D50u /* "STMP" */

#pragma pack(1)
/* 新用户状态布局（#pragma pack(1) 下 111 字节，大小由 save_flash.c 断言） */
typedef struct
{
    uint8_t header;      // 布局标识 = HEADER_VALUE
    fc_effect_t fc_save; // 幻彩/开关等用户状态快照
    int8_t ble_state;    // BLE 模块开关（默认 1=开）
} save_flash_t;

/* 旧版用户状态布局（119 字节，配对码在末尾）；只读，用于迁移旧配对码 */
typedef struct
{
    uint8_t header;       // 旧布局标识 = LEGACY_HEADER_VALUE
    fc_effect_t fc_save;  // 旧布局的灯效/开关快照（不恢复，迁移后直接覆盖）
    int8_t ble_state;     // 旧布局的 BLE 开关
    uint32_t rf433_code;  // 433 遥控地址 1
    uint32_t rf433_code2; // 433 遥控地址 2
} legacy_save_flash_t;

/* 433 配对区（16 字节）：升级默认覆盖不写它，可独立于用户状态保留 */
typedef struct
{
    uint32_t magic;       // USER_PAIR_STORE_MAGIC
    uint8_t version;      // USER_PAIR_STORE_VERSION
    uint8_t reserved[3];  // 写出的值恒为 0，占位到 4 字节边界
    uint32_t rf433_code;  // 433 遥控地址 1
    uint32_t rf433_code2; // 433 遥控地址 2
} user_pair_store_t;

/* 升级戳（32 字节）：魔数、产品 ID、schema 或构建戳任一不符即触发默认覆盖 */
typedef struct
{
    uint32_t magic;      // USER_UPGRADE_STAMP_MAGIC
    uint16_t product_id; // USER_CFG_PRODUCT_ID
    uint16_t schema_ver; // USER_CFG_SCHEMA_VER
    char build_stamp[USER_CFG_BUILD_STAMP_LEN]; // USER_CFG_BUILD_STAMP，含结尾 0
} user_upgrade_stamp_t;
#pragma pack()

void save_user_data_area3(void);
void save_user_data_area3_deal(void);

#endif
