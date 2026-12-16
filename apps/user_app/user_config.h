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
 * 升级后的默认值迁移
 *
 * 版本号单独占一个 VM key：它管"内容要不要更新"，
 * 和 save_flash.h 的 HEADER_VALUE（管"结构能不能读"）是两件事。
 * 动 HEADER_VALUE 会把遥控配对码一起清掉，别混用。
 *
 * USER_CFG_VER：高字节=产品代次，低字节=同代修订
 * ============================================================ */
#define USER_CFG_VER 0x0201
#define CFG_USER_CFG_VER                                                       \
    48 /* 用户自定义区 1~49；注意 48 在 user_cfg_id.h 里已分配给
                                           VM_VIR_ALM_TIME（虚拟 RTC，当前未启用）；启用虚拟 RTC 前需换号 */
#define USER_CFG_BT_NAME "MT2110" /* 升级后写进 VM，下次上电生效 */

#endif /* __USER_CONFIG_H__ */
