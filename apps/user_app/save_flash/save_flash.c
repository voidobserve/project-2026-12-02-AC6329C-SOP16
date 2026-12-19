/**
 * @file    save_flash.c
 * @brief   用户状态、433 配对码与升级戳的 VM 存取及升级默认覆盖
 * @depend  user_config.h、save_flash.h、rf433.h
 *
 * 升级默认覆盖只重置用户状态，不清 433 配对区：用户状态/433 配对码/升级戳
 * 分别存 VM key CFG_USER_LED_LEDGTH_DATA / CFG_USER_CFG_PAIR / CFG_USER_CFG_STAMP；
 * 按“配对区 → 用户状态 → 蓝牙名 → 升级戳”写入，任一步失败即停止且不写升级戳
 * （下次上电重跑）。
 */
#include "app_config.h"
#include "system/includes.h"
#include "syscfg_id.h"
#include "user_config.h"
#include "save_flash.h"
#include "rf433.h"
#include "string.h"

#define CFG_USER_LED_LEDGTH_DATA 3 /* 用户状态（save_flash_t）的 VM key */

#define USER_RF433_UNPAIRED_CODE 0xFFFFFFFEu /* 未配对默认地址，同 rf433_app.c 初值 */
#define USER_RF433_REPAIR_CODE 0xFFFFu /* 强制重配时的占位地址 */

extern uint32_t RF433_CODE;  // 433 遥控地址 1（rf433_app.c 定义）
extern uint32_t RF433_CODE2; // 433 遥控地址 2（rf433_app.c 定义）
extern void bt_set_local_name(char *name, uint8_t len); // 同步 BLE 运行时名称

uint8_t ble_state = 1; // 默认开启BLE模块

static uint32_t save_user_data_area3_timeout_p10ms_count = 0; /* 保存倒计时，1 计数 = 10ms */
static uint8_t save_user_data_area3_retry_count = 0; /* 连续写失败已重试次数 */
static user_pair_store_t user_pair_store_cache; /* 最近一次读/写成功的配对区内容 */
static uint8_t user_pair_store_cache_valid; /* 1=缓存来自有效读取或成功写入 */

#define USER_SAVE_RETRY_MAX 3 /* 首次写失败后最多再重试 3 次（共 4 次尝试） */
#define USER_SAVE_DELAY_P10MS 30 /* 每次保存/重试前的延时（10ms 计数） */

/* key 3 的读取缓冲：按较长的旧布局大小读取，再按返回长度与 header 区分
 * 新状态/旧布局，因此用两者联合体承载同一段原始数据。 */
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
                                uint8_t *state_valid, uint8_t *legacy_valid);
static int user_cfg_defaults_commit(void);
static int user_cfg_state_save(void);
static int user_cfg_bt_name_apply(void);
static void user_cfg_stamp_fill(user_upgrade_stamp_t *stamp);
static uint8_t user_cfg_stamp_is_current(const user_upgrade_stamp_t *stamp);
static int user_cfg_stamp_save(void);
static uint8_t user_cfg_stamp_read(void);
static uint8_t user_pair_store_is_valid(const user_pair_store_t *store);
static void user_pair_store_cache_set(uint32_t code1, uint32_t code2);
static int user_pair_store_write(uint32_t code1, uint32_t code2);
static uint8_t user_pair_store_load(void);
static int user_pair_store_sync(void);

/**
 * @brief 用两个 433 地址重建配对区 RAM 缓存并标记有效
 *
 * 只更新 RAM 缓存，不写 VM；先整体清零，reserved 固定为 0。
 * @param code1 433 遥控地址 1
 * @param code2 433 遥控地址 2
 */
static void user_pair_store_cache_set(uint32_t code1, uint32_t code2)
{
    memset(&user_pair_store_cache, 0, sizeof(user_pair_store_cache));
    user_pair_store_cache.magic = USER_PAIR_STORE_MAGIC;
    user_pair_store_cache.version = USER_PAIR_STORE_VERSION;
    user_pair_store_cache.rf433_code = code1;
    user_pair_store_cache.rf433_code2 = code2;
    user_pair_store_cache_valid = 1;
}

/**
 * @brief 判断配对区内容是否为当前魔数与版本
 *
 * 只看魔数和版本，不检查两个地址是否为未配对值。
 * @param store 指向刚读出的配对区数据
 * @return 1=魔数与版本均匹配；0=任一不符
 */
static uint8_t user_pair_store_is_valid(const user_pair_store_t *store)
{
    if (store->magic != USER_PAIR_STORE_MAGIC)
        return 0;
    if (store->version != USER_PAIR_STORE_VERSION)
        return 0;
    return 1;
}

/**
 * @brief 把两个 433 地址写入独立配对区并更新 RAM 缓存
 *
 * 写入长度不符时返回 -1 且不改缓存，下次同步会重新写入。
 * @param code1 433 遥控地址 1
 * @param code2 433 遥控地址 2
 * @return 0=配对区整块写入成功；-1=写入失败
 */
static int user_pair_store_write(uint32_t code1, uint32_t code2)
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

/**
 * @brief 把 RAM 中的 433 地址同步到独立配对区
 *
 * 缓存有效且两个地址都与当前全局值一致时不写 VM，避免上电和每次保存都
 * 擦写配对区；不一致或缓存无效时立即写入。
 * @return 0=已一致或写入成功；-1=写入失败
 */
static int user_pair_store_sync(void)
{
    if (user_pair_store_cache_valid &&
        user_pair_store_cache.rf433_code == RF433_CODE &&
        user_pair_store_cache.rf433_code2 == RF433_CODE2)
        return 0;

    return user_pair_store_write(RF433_CODE, RF433_CODE2);
}

/**
 * @brief 上电从独立配对区读取两个 433 地址
 *
 * 只有读满整块且魔数/版本有效时才覆盖 RF433_CODE 与 RF433_CODE2 并填充
 * 缓存；失败时全局值保持调用前初值，由调用方决定是否回退旧布局迁移。
 * @return 1=读到有效配对区；0=无数据/长度不符/魔数或版本不符
 */
static uint8_t user_pair_store_load(void)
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

/**
 * @brief 把当前用户状态（灯效、开关、BLE 状态）写入 VM key 3
 *
 * 只写新布局 save_flash_t（header=HEADER_VALUE），不包含 433 配对码；
 * 先整体清零再填已知字段，未用字节固定为 0。
 * @return 0=整块写入成功；-1=写入长度不符
 */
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

/**
 * @brief 把出厂蓝牙名写入 VM 并同步 BLE 运行时名称
 *
 * 固定写满 USER_CFG_BT_NAME_STORE_LEN 字节零填充：VM 对同长度条目做前缀去重，
 * 若旧名更长且以新名开头，只写短长度会保留旧尾部，第二次上电又读出旧名。
 * BLE 初始化晚于 my_main()，写完 VM 还要调 bt_set_local_name() 保证首启生效。
 * @return 0=整块存储长度写入成功；-1=写入长度不符
 */
static int user_cfg_bt_name_apply(void)
{
    uint8_t name_data[USER_CFG_BT_NAME_STORE_LEN];
    int ret;

    memset(name_data, 0, sizeof(name_data));
    memcpy(name_data, USER_CFG_BT_NAME, sizeof(USER_CFG_BT_NAME) - 1);
    ret = syscfg_write(CFG_BT_NAME, name_data, sizeof(name_data));
    /* BLE 初始化晚于 my_main()：这里同步运行时名字，保证首启即生效 */
    bt_set_local_name((char *)USER_CFG_BT_NAME, sizeof(USER_CFG_BT_NAME) - 1);
    USER_DEBUG_PRINTF("user cfg bt name: %s\n", USER_CFG_BT_NAME);
    return (ret == (int)sizeof(name_data)) ? 0 : -1;
}

/**
 * @brief 用当前固件的产品 ID、schema 版本和构建戳填充升级戳
 *
 * 先整体清零，构建戳尾部未用字节固定为 0，整块比较才稳定。
 * @param stamp 输出缓冲，由调用方提供
 */
static void user_cfg_stamp_fill(user_upgrade_stamp_t *stamp)
{
    memset(stamp, 0, sizeof(*stamp));
    stamp->magic = USER_UPGRADE_STAMP_MAGIC;
    stamp->product_id = USER_CFG_PRODUCT_ID;
    stamp->schema_ver = USER_CFG_SCHEMA_VER;
    memcpy(stamp->build_stamp, USER_CFG_BUILD_STAMP,
           sizeof(USER_CFG_BUILD_STAMP));
}

/**
 * @brief 判断读到的升级戳是否与当前固件完全一致
 *
 * 整块逐字节比较：魔数、产品 ID、schema 版本或构建戳任一不同（构建戳含
 * 尾部 0 整段比较）都视为不一致，从而触发默认覆盖。
 * @param stamp 待比较的升级戳
 * @return 1=完全一致；0=不一致
 */
static uint8_t user_cfg_stamp_is_current(const user_upgrade_stamp_t *stamp)
{
    user_upgrade_stamp_t current;

    user_cfg_stamp_fill(&current);
    return (memcmp(stamp, &current, sizeof(current)) == 0) ? 1 : 0;
}

/**
 * @brief 把当前固件的升级戳写入 VM key CFG_USER_CFG_STAMP
 *
 * 升级戳是默认覆盖流程的最后一步，写成功才表示本次覆盖完成。
 * @return 0=整块写入成功；-1=写入长度不符
 */
static int user_cfg_stamp_save(void)
{
    user_upgrade_stamp_t stamp;
    int ret;

    user_cfg_stamp_fill(&stamp);
    ret = syscfg_write(CFG_USER_CFG_STAMP, (u8 *)&stamp, sizeof(stamp));
    return (ret == (int)sizeof(stamp)) ? 0 : -1;
}

/**
 * @brief 读取并校验升级戳是否属于当前固件
 *
 * 只有读满整块且内容与当前固件完全一致才有效；读失败、长度不符或内容不符
 * 都返回 0，调用方据此重新执行默认覆盖。
 * @return 1=升级戳匹配当前固件；0=缺失/长度不符/内容不一致
 */
static uint8_t user_cfg_stamp_read(void)
{
    user_upgrade_stamp_t stamp;
    int res;

    memset(&stamp, 0, sizeof(stamp));
    res = syscfg_read(CFG_USER_CFG_STAMP, (u8 *)&stamp, sizeof(stamp));
    return (res == (int)sizeof(stamp) && user_cfg_stamp_is_current(&stamp))
               ? 1
               : 0;
}

/**
 * @brief 把 RAM 用户状态恢复为产品默认值
 *
 * 以 fc_data_init() 为唯一来源：fc_effect 先清零再初始化，总开关与各灯开关回
 * 出厂默认，last_* 为 ON；BLE 状态置 1，段1 动画索引回 0。只改 RAM，不处理配对码。
 */
static void user_cfg_defaults_apply(void)
{
    memset(&fc_effect, 0, sizeof(fc_effect));
    fc_data_init();
    ble_state = 1;
    mid_spectrum_i = 0;
}

/**
 * @brief 从 VM key 3 读取原始状态，按返回长度与 header 判别新旧布局
 *
 * key 3 同时承载新状态（header=HEADER_VALUE）和旧版（header=LEGACY_HEADER_VALUE，
 * 末尾带两个配对码）。缓冲按旧布局大小准备；返回长度与 header 都匹配才置有效位。
 * 旧布局仅支持仓库当前这一版，只为一次性读取旧版配对码。
 * @param state_buf 输出：原始读取缓冲（新/旧布局共用）
 * @param state_valid 输出：1=读到有效的新状态；0=无效
 * @param legacy_valid 输出：1=读到旧版布局；0=非旧版布局
 */
static void user_cfg_state_read(save_flash_read_buf_t *state_buf,
                                uint8_t *state_valid, uint8_t *legacy_valid)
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

    /* 旧布局只认仓库当前这一版，不能当新状态读取类型 */
    if (res == (int)sizeof(legacy_save_flash_t) &&
        state_buf->legacy.header == LEGACY_HEADER_VALUE)
        *legacy_valid = 1;
}

/**
 * @brief 执行一次升级默认覆盖并按固定顺序落盘
 *
 * 顺序：应用默认值 → 同步/迁移配对区 → 写用户状态 → 写蓝牙名 → 最后写升级戳。
 * 配对区只写当前 433 地址，不清配对码；任一步失败立即返回 -1 且不写升级戳，
 * 下次上电会重新执行整套覆盖，已成功的步骤可安全重做。
 * @return 0=全部写入成功；-1=任一步失败（升级戳未更新）
 */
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

/**
 * @brief 启动时加载用户状态，必要时执行升级默认覆盖
 *
 * 流程：433 地址先置未配对并读取独立配对区；配对区无效而旧布局有效时从旧布局
 * 迁移两个配对码，再按调试宏决定是否强制重配。升级戳缺失/不一致或新状态无效时，
 * 保留（迁移后的）配对码并执行默认覆盖；否则加载新状态并同步一次配对区。
 * @note 默认覆盖失败时本次不重试，升级戳仍未更新，下次上电会重跑；此时 RAM
 *       已是默认值，本次继续启动。
 */
static void user_cfg_state_init(void)
{
    save_flash_read_buf_t state_buf;
    uint8_t state_valid = 0;
    uint8_t legacy_valid = 0;
    uint8_t pair_store_valid = 0;
    uint8_t stamp_current = 0;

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
        /* 失败时升级戳未写，下次上电仍会走到这里；RAM 已恢复默认值，本次继续启动 */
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

/**
 * @brief 上电初始化用户状态，并按板级灯数修正灯珠数
 *
 * 先加载/默认覆盖 VM 用户状态，再用 fc_led_num_fix() 把灯数固定为板级
 * 配置，避免旧固件保存的灯数让输出长度小于当前灯板。
 */
void read_flash_device_status_init(void)
{
    user_cfg_state_init();
    fc_led_num_fix();
}

/**
 * @brief 立即把配对区与用户状态写入 VM
 *
 * 先同步配对区，再写用户状态；两步都会尝试，任一步失败只打印日志并返回 -1。
 * 不回滚已成功的一步，也不写升级戳（升级戳只由默认覆盖流程写）。
 * @return 0=两块都写成功；-1=至少一块失败
 */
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

/**
 * @brief 请求延时保存用户状态（重置倒计时与重试计数）
 *
 * 把倒计时重置为 USER_SAVE_DELAY_P10MS 个 10ms 计数：连续命令会不断顺延，
 * 空闲满整个窗口才真正写 VM，减少擦写次数；也用于写失败后重新发起保存。
 * save_user_data_area3_deal() 由 task_timer_10ms_isr 每 10ms 调用一次，
 * 负责递减倒计时并落盘。
 */
void save_user_data_area3(void)
{
    save_user_data_area3_retry_count = 0;
    save_user_data_area3_timeout_p10ms_count = USER_SAVE_DELAY_P10MS;
}

/**
 * @brief 10ms 周期递减保存倒计时，到点后写一次用户状态
 *
 * 由 task_timer_10ms_isr 每 10ms 调用一次。倒计时为 0 或未归零时直接返回；
 * 到点写 VM：成功则清重试计数；失败且未达 USER_SAVE_RETRY_MAX 时计一次
 * 重试并重新装入 USER_SAVE_DELAY_P10MS；重试耗尽则清计数并停止尝试，等下
 * 一次 save_user_data_area3() 重新发起。
 */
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
        save_user_data_area3_timeout_p10ms_count = USER_SAVE_DELAY_P10MS;
        USER_DEBUG_PRINTF("save retry %d\n", save_user_data_area3_retry_count);
        return;
    }
    save_user_data_area3_retry_count = 0;
    USER_DEBUG_PRINTF("save retry exhausted\n");
}
