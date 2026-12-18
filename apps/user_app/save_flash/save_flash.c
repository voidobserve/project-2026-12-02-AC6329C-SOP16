#include "app_config.h"
#include "system/includes.h"
#include "syscfg_id.h"
#include "user_config.h"
#include "save_flash.h"
#include "rf433.h"
#include "string.h"

#define CFG_USER_LED_LEDGTH_DATA 3

#define USER_RF433_UNPAIRED_CODE 0xFFFFFFFEu
#define USER_RF433_REPAIR_CODE 0xFFFFu

extern u32 RF433_CODE;
extern u32 RF433_CODE2;
extern void bt_set_local_name(char *name, u8 len);

u8 ble_state = 1; // 默认开启BLE模块

/* 写 FLASH 超时自动保存计数 */
static uint32_t save_user_data_area3_timeout_p10ms_count = 0;
static u8 save_user_data_area3_retry_count = 0;
static user_pair_store_t user_pair_store_cache;
static u8 user_pair_store_cache_valid;

#define USER_SAVE_RETRY_MAX 3

typedef union
{
    save_flash_t state;
    legacy_save_flash_t legacy;
} save_flash_read_buf_t;

/* 编译期保护：布局/名字/构建戳长度不满足预期时直接编译失败，避免静默越界或错读 */
typedef char user_cfg_state_size_check[
    (sizeof(save_flash_t) == 111) ? 1 : -1];
typedef char user_cfg_legacy_size_check[
    (sizeof(legacy_save_flash_t) == 119) ? 1 : -1];
typedef char user_cfg_pair_size_check[
    (sizeof(user_pair_store_t) == 16) ? 1 : -1];
typedef char user_cfg_stamp_size_check[
    (sizeof(user_upgrade_stamp_t) == 32) ? 1 : -1];
typedef char user_cfg_bt_name_len_check[
    (sizeof(USER_CFG_BT_NAME) <= USER_CFG_BT_NAME_STORE_LEN) ? 1 : -1];
typedef char user_cfg_build_stamp_len_check[
    (sizeof(USER_CFG_BUILD_STAMP) <= USER_CFG_BUILD_STAMP_LEN) ? 1 : -1];

static void user_cfg_defaults_apply(void);
static void user_cfg_state_init(void);
static void user_cfg_state_read(save_flash_read_buf_t *state_buf,
                                u8 *state_valid, u8 *legacy_valid);
static int user_cfg_defaults_commit(void);
static int user_cfg_state_save(void);
static int user_cfg_bt_name_apply(void);
static void user_cfg_stamp_fill(user_upgrade_stamp_t *stamp);
static u8 user_cfg_stamp_is_current(const user_upgrade_stamp_t *stamp);
static int user_cfg_stamp_save(void);
static u8 user_cfg_stamp_read(void);
static u8 user_pair_store_is_valid(const user_pair_store_t *store);
static void user_pair_store_cache_set(u32 code1, u32 code2);
static int user_pair_store_write(u32 code1, u32 code2);
static u8 user_pair_store_load(void);
static int user_pair_store_sync(void);

static void user_pair_store_cache_set(u32 code1, u32 code2)
{
    memset(&user_pair_store_cache, 0, sizeof(user_pair_store_cache));
    user_pair_store_cache.magic = USER_PAIR_STORE_MAGIC;
    user_pair_store_cache.version = USER_PAIR_STORE_VERSION;
    user_pair_store_cache.rf433_code = code1;
    user_pair_store_cache.rf433_code2 = code2;
    user_pair_store_cache_valid = 1;
}

static u8 user_pair_store_is_valid(const user_pair_store_t *store)
{
    if (store->magic != USER_PAIR_STORE_MAGIC)
        return 0;
    if (store->version != USER_PAIR_STORE_VERSION)
        return 0;
    return 1;
}

static int user_pair_store_write(u32 code1, u32 code2)
{
    user_pair_store_t store;
    int ret;

    memset(&store, 0, sizeof(store));
    store.magic = USER_PAIR_STORE_MAGIC;
    store.version = USER_PAIR_STORE_VERSION;
    store.rf433_code = code1;
    store.rf433_code2 = code2;
    ret = syscfg_write(CFG_USER_CFG_PAIR, (u8 *)&store, sizeof(store));
    if (ret != (int)sizeof(store))
        return -1;

    user_pair_store_cache_set(code1, code2);
    return 0;
}

static int user_pair_store_sync(void)
{
    if (user_pair_store_cache_valid &&
        user_pair_store_cache.rf433_code == RF433_CODE &&
        user_pair_store_cache.rf433_code2 == RF433_CODE2)
        return 0;

    return user_pair_store_write(RF433_CODE, RF433_CODE2);
}

static u8 user_pair_store_load(void)
{
    user_pair_store_t store;
    int res;

    memset(&store, 0, sizeof(store));
    res = syscfg_read(CFG_USER_CFG_PAIR, (u8 *)&store, sizeof(store));
    if (res != (int)sizeof(store) || !user_pair_store_is_valid(&store))
        return 0;

    RF433_CODE = store.rf433_code;
    RF433_CODE2 = store.rf433_code2;
    user_pair_store_cache_set(RF433_CODE, RF433_CODE2);
    return 1;
}

static int user_cfg_state_save(void)
{
    save_flash_t save_data;
    int ret;

    memset(&save_data, 0, sizeof(save_data));
    save_data.header = HEADER_VALUE;
    save_data.ble_state = ble_state;
    memcpy((u8 *)&save_data.fc_save, (u8 *)&fc_effect, sizeof(fc_effect));
    ret = syscfg_write(CFG_USER_LED_LEDGTH_DATA, (u8 *)&save_data,
                       sizeof(save_data));
    return (ret == (int)sizeof(save_data)) ? 0 : -1;
}

static int user_cfg_bt_name_apply(void)
{
    u8 name_data[USER_CFG_BT_NAME_STORE_LEN];
    int ret;

    /*
     * 固定写 32 字节零填充：VM 对同长度条目做前缀去重；若旧名更长且
     * 恰好以新名开头，只写短长度会保留旧尾部，第二次上电又读出旧名。
     */
    memset(name_data, 0, sizeof(name_data));
    memcpy(name_data, USER_CFG_BT_NAME, sizeof(USER_CFG_BT_NAME) - 1);
    ret = syscfg_write(CFG_BT_NAME, name_data, sizeof(name_data));
    /* BLE 初始化晚于 my_main()：这里同步运行时名字，保证首启即生效 */
    bt_set_local_name((char *)USER_CFG_BT_NAME, sizeof(USER_CFG_BT_NAME) - 1);
    USER_DEBUG_PRINTF("user cfg bt name: %s\n", USER_CFG_BT_NAME);
    return (ret == (int)sizeof(name_data)) ? 0 : -1;
}

static void user_cfg_stamp_fill(user_upgrade_stamp_t *stamp)
{
    memset(stamp, 0, sizeof(*stamp));
    stamp->magic = USER_UPGRADE_STAMP_MAGIC;
    stamp->product_id = USER_CFG_PRODUCT_ID;
    stamp->schema_ver = USER_CFG_SCHEMA_VER;
    memcpy(stamp->build_stamp, USER_CFG_BUILD_STAMP,
           sizeof(USER_CFG_BUILD_STAMP));
}

static u8 user_cfg_stamp_is_current(const user_upgrade_stamp_t *stamp)
{
    user_upgrade_stamp_t current;

    user_cfg_stamp_fill(&current);
    return (memcmp(stamp, &current, sizeof(current)) == 0) ? 1 : 0;
}

static int user_cfg_stamp_save(void)
{
    user_upgrade_stamp_t stamp;
    int ret;

    user_cfg_stamp_fill(&stamp);
    ret = syscfg_write(CFG_USER_CFG_STAMP, (u8 *)&stamp, sizeof(stamp));
    return (ret == (int)sizeof(stamp)) ? 0 : -1;
}

static u8 user_cfg_stamp_read(void)
{
    user_upgrade_stamp_t stamp;
    int res;

    memset(&stamp, 0, sizeof(stamp));
    res = syscfg_read(CFG_USER_CFG_STAMP, (u8 *)&stamp, sizeof(stamp));
    return (res == (int)sizeof(stamp) && user_cfg_stamp_is_current(&stamp))
               ? 1
               : 0;
}

static void user_cfg_defaults_apply(void)
{
    /*
     * 产品默认态以 fc_data_init() 为唯一来源：fc_effect 先清零再初始化，
     * 开关也回到出厂默认（OFF），last_* 为 ON；配对码不在这里处理。
     */
    memset(&fc_effect, 0, sizeof(fc_effect));
    fc_data_init();
    ble_state = 1;
    mid_spectrum_i = 0;
}

/*
 * key 3 同时承载新旧两种布局：新状态（header 0xAB，111 字节）和旧版
 * （header 0xAA，119 字节，配对码在结构末尾）。旧布局仅支持仓库当前
 * 这一版，只为一次性读取旧版配对码。
 */
static void user_cfg_state_read(save_flash_read_buf_t *state_buf,
                                u8 *state_valid, u8 *legacy_valid)
{
    int res;

    *state_valid = 0;
    *legacy_valid = 0;
    memset(state_buf, 0, sizeof(*state_buf));
    res = syscfg_read(CFG_USER_LED_LEDGTH_DATA, (u8 *)state_buf,
                      sizeof(*state_buf));
    if (res == (int)sizeof(save_flash_t) &&
        state_buf->state.header == HEADER_VALUE) {
        *state_valid = 1;
        return;
    }

    if (res == (int)sizeof(legacy_save_flash_t) &&
        state_buf->legacy.header == LEGACY_HEADER_VALUE)
        *legacy_valid = 1;
}

static int user_cfg_defaults_commit(void)
{
    user_cfg_defaults_apply();

    /* 先迁移/初始化配对区，再覆盖旧状态；失败时不写升级戳，下次重跑 */
    if (user_pair_store_sync() != 0) {
        USER_DEBUG_PRINTF("user cfg defaults: pair save failed\n");
        return -1;
    }
    if (user_cfg_state_save() != 0) {
        USER_DEBUG_PRINTF("user cfg defaults: state save failed\n");
        return -1;
    }
    if (user_cfg_bt_name_apply() != 0) {
        USER_DEBUG_PRINTF("user cfg defaults: bt name save failed\n");
        return -1;
    }
    if (user_cfg_stamp_save() != 0) {
        USER_DEBUG_PRINTF("user cfg defaults: stamp save failed\n");
        return -1;
    }

    USER_DEBUG_PRINTF("user cfg defaults applied: pair=%08x,%08x build=%s\n",
                      RF433_CODE, RF433_CODE2, USER_CFG_BUILD_STAMP);
    return 0;
}

/*
 * 启动时的用户状态入口：
 *   - 升级戳缺失/产品 ID/schema/构建戳不一致，或新状态无效：
 *     保留配对码，重置产品默认值，按“配对区 → 状态 → 蓝牙名 → 升级戳”写入；
 *   - 升级戳匹配且新状态有效：正常加载，不改默认值、不写升级戳。
 */
static void user_cfg_state_init(void)
{
    save_flash_read_buf_t state_buf;
    u8 state_valid = 0;
    u8 legacy_valid = 0;
    u8 pair_store_valid = 0;
    u8 stamp_current = 0;

    RF433_CODE = USER_RF433_UNPAIRED_CODE;
    RF433_CODE2 = USER_RF433_UNPAIRED_CODE;
    user_pair_store_cache_valid = 0;

    pair_store_valid = user_pair_store_load();
    user_cfg_state_read(&state_buf, &state_valid, &legacy_valid);
    if (!pair_store_valid && legacy_valid) {
        RF433_CODE = state_buf.legacy.rf433_code;
        RF433_CODE2 = state_buf.legacy.rf433_code2;
    }

#if USER_RF433_FORCE_REPAIR_ON_BOOT
    RF433_CODE = USER_RF433_REPAIR_CODE;
    RF433_CODE2 = USER_RF433_REPAIR_CODE;
#endif

    stamp_current = user_cfg_stamp_read();
    if (!stamp_current || !state_valid) {
        (void)user_cfg_defaults_commit();
        return;
    }

    memcpy((u8 *)&fc_effect, (u8 *)&state_buf.state.fc_save,
           sizeof(fc_effect));
    ble_state = state_buf.state.ble_state;
    if (user_pair_store_sync() != 0)
        USER_DEBUG_PRINTF("user pair store sync failed\n");

    USER_DEBUG_PRINTF("vm read rgbw on_off: l%d , n%d\n",
                      fc_effect.last_rgbw_on_off_flag,
                      fc_effect.rgbw_on_off_flag);
    USER_DEBUG_PRINTF("vm read led  on_off: l%d , n%d\n",
                      fc_effect.last_led_on_off_flag,
                      fc_effect.led_on_off_flag);
    USER_DEBUG_PRINTF("vm read led1 on_off: l%d , n%d\n",
                      fc_effect.last_led1_on_off_flag,
                      fc_effect.led1_on_off_flag);
}

void read_flash_device_status_init(void)
{
    user_cfg_state_init();
    fc_led_num_fix();
}

static int save_user_data_area3_now(void)
{
    int pair_ret;
    int state_ret;

    USER_DEBUG_PRINTF("%s\n", __func__);
    pair_ret = user_pair_store_sync();
    if (pair_ret != 0)
        USER_DEBUG_PRINTF("save pair store failed\n");
    state_ret = user_cfg_state_save();
    if (state_ret != 0)
        USER_DEBUG_PRINTF("save area3 failed\n");
    return (pair_ret == 0 && state_ret == 0) ? 0 : -1;
}

void save_user_data_area3(void)
{
    save_user_data_area3_retry_count = 0;
    save_user_data_area3_timeout_p10ms_count = 30;
}

void save_user_data_area3_deal(void)
{
    if (!save_user_data_area3_timeout_p10ms_count)
        return;
    if (--save_user_data_area3_timeout_p10ms_count != 0)
        return;

    if (save_user_data_area3_now() == 0) {
        save_user_data_area3_retry_count = 0;
        return;
    }
    if (save_user_data_area3_retry_count < USER_SAVE_RETRY_MAX) {
        save_user_data_area3_retry_count++;
        save_user_data_area3_timeout_p10ms_count = 30;
        USER_DEBUG_PRINTF("save retry %d\n", save_user_data_area3_retry_count);
        return;
    }
    save_user_data_area3_retry_count = 0;
    USER_DEBUG_PRINTF("save retry exhausted\n");
}

void read_user_data_area3(void)
{
}
