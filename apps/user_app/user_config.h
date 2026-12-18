#ifndef __USER_CONFIG_H__
#define __USER_CONFIG_H__

/* ============================================================
 * 用户区配置（本工程唯一的用户级开关集中地）
 *
 * USER_DEBUG_LOG_ENABLE：
 *   1 = 打开用户区所有调试打印；板级配置会据此把 TCFG_UART0_ENABLE 打开
 *   0 = 全部关掉（正式版本必须为 0：打印占串口时间、增代码体积）
 *
 * 注意：本文件由 board_ac632n_demo_cfg.h 第 5 行很早包含，
 *       板级文件里不要再定义同名宏，否则后定义的会覆盖这里的值
 *       （杰理编译带 -w，重定义警告会被吞掉，很难查）。
 * ============================================================ */
#define USER_DEBUG_LOG_ENABLE 1

#if USER_DEBUG_LOG_ENABLE
#define USER_DEBUG_PRINTF(...) printf(__VA_ARGS__)
#else
#define USER_DEBUG_PRINTF(...) ((void)0)
#endif

/* ============================================================
 * 433 调试开关
 *
 * 1 = 每次上电把已配对遥控地址清成 0xFFFF（强制重新配对）
 * 0 = 正常从 VM 读取配对码（默认；正式版必须为 0）
 *
 * 与 USER_DEBUG_LOG_ENABLE 分开：开调试打印不应把配对码清掉。
 * ============================================================ */
#define USER_RF433_FORCE_REPAIR_ON_BOOT 0

/* ============================================================
 * 段1 单灯索引诊断模式（临时，确认灯珠排列顺序用）
 *
 * 1 = 上电自动进入：屏蔽全部正常灯效，整灯只亮 1 颗，按段1索引
 *     0 → 最后 → 0 → 最后循环；索引 0 和最后为白，上行为绿、下行为蓝。
 *     不需要主控发总开机命令；整期间 RGB 段与段2 均不输出。
 * 0 = 正常模式（正式版本必须为 0）。
 *
 * USER_SEG1_ORDER_TEST_LEN：诊断扫描的候选颗数，默认 80（客户 HTML 10 列合计）。
 *   诊断时临时按该值配置段1有效长度；实际灯珠少于该值时，末端多余数据被灯带丢弃，
 *   看“最后亮到哪个索引”即可确认真实颗数（若实测为 77，也可把此值改成 77）。
 * 测完/出正式包前把 ENABLE 改回 0；正常模式段1段长仍是板级配置的 77。
 * ============================================================ */
#define USER_SEG1_ORDER_TEST_ENABLE 1
#if USER_SEG1_ORDER_TEST_ENABLE
#define USER_SEG1_ORDER_TEST_LEN 80
#define USER_SEG1_ORDER_TEST_STEP_MS 250
#endif

/* ============================================================
 * 升级默认覆盖与 433 配对码存储
 *
 * USER_CFG_PRODUCT_ID / USER_CFG_SCHEMA_VER / USER_CFG_BUILD_STAMP：
 *   一起写入独立 VM key CFG_USER_CFG_STAMP；任意一项与当前固件不一致，
 *   就按产品默认值覆盖（蓝牙名、灯数/默认模式、开关等）。
 *   构建戳自动取编译日期时间，每个发布包唯一，不需要手工改版本号。
 *
 * 433 配对码独立存放在 CFG_USER_CFG_PAIR，升级默认覆盖不写它；
 * 旧仓库布局的配对码由 save_flash.c 一次性迁移到新区域。
 *
 * 旧 USER_CFG_VER/CFG_USER_CFG_VER(key 48) 已退役；旧 key 3 旧布局
 * 只用于一次性读取配对码，新状态写回 key 3 的新布局。
 * ============================================================ */
#define USER_CFG_PRODUCT_ID 0x2110
#define USER_CFG_SCHEMA_VER 0x0300
#define USER_CFG_BUILD_STAMP                                                       \
    (__DATE__ " " __TIME__) /* 每次构建由 bd19 Makefile 强制重编 save_flash.c 刷新 */
#define USER_CFG_BUILD_STAMP_LEN 24
#define CFG_USER_CFG_STAMP 44 /* 用户自定义区 1~49；44/45 未被 user_cfg_id.h 占用 */
#define CFG_USER_CFG_PAIR 45
#define USER_CFG_BT_NAME "MT2110" /* 升级后首启写 VM 并更新运行时名 */
#define USER_CFG_BT_NAME_STORE_LEN 32 /* CFG_BT_NAME 存储长度，对齐 LOCAL_NAME_LEN */

#endif /* __USER_CONFIG_H__ */
