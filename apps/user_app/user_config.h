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
 * 段1 七配色频谱动画（10 列蛇形折叠拱形灯板）
 *
 * 1 = 段1 使用客户提供的 10 列布局与七套纯色配色：列高表与蛇形映射在 led_strand_effect.c
 *     （seg1_anim_col_h/base，合计由 SEG1_ANIM_TOTAL_LEDS 表示），底部对齐；
 *     段长以板级 USER_WS2812_SEGMENT_1_LEN 为准，必须与该映射总颗数一致（有编译期检查）。
 *     只做正向柱，7 套配色作为动画索引 0~6（默认 0 经典三段；0x05 0x09 立即切下一索引；
 *     30s 到点且段1全黑时自动切下一索引；不实现中心/镜像等其它形态、不做自动换色）。
 *     驱动=主控能量帧（0x04）原始值经设备端 AGC（近期有效能量参考归一）生成单值目标
 *     （mid_energy_target_q10；平时慢跟约 2s、大偏离快跟约 0.3s；二次曲线均值约 39% 高、
 *     约 1.76 倍参考满高，强峰目标≥75% 时快升，令强峰可到 100% 幅度）；
 *     adc<=SEG1_ANIM_ADC_GATE 或超过 MID_MUSIC_TIMEOUT_MS 无新帧即全灭；
 *     旧 mid_music_level 只用于日志/旧回退；
 *     10 列共用同一总能量电平（正向柱同比例升降，不做列权重）；颜色用纯绿/纯黄/纯红等高饱和纯色，
 *     不沿用原稿偏白色值；白峰是独立单点（每列仅在未点亮行写 1 个纯白像素，不与柱色叠加、不混色）；
 *     未点亮行不铺底色（写 0）；无能量时整段 USER_WS2812_SEGMENT_1_LEN 颗写 0。
 *     灯珠映射按现场实测的蛇形绕线（偶数列从下往上，奇数列从上往下）。
 * 0 = 回退旧 5 款 mid_spectrum_effect（仅备用；段1 颗数按板级 USER_WS2812_SEGMENT_1_LEN）。
 * ============================================================ */
#define USER_SEG1_ANIM_ENABLE 1

/* ============================================================
 * 段1 单灯索引诊断模式（默认关闭；仅需要复测灯珠顺序时临时打开）
 *
 * 1 = 上电自动进入：屏蔽全部正常灯效，整灯只亮 1 颗，按段1索引
 *     0 → 最后 → 0 → 最后循环；索引 0 和最后为白，上行为绿、下行为蓝。
 *     不需要主控发总开机命令；整期间 RGB 段与段2 均不点亮（仍发全 0 帧）。
 * 0 = 正常模式（默认；正式版本必须为 0）。
 *
 * 扫描范围 = 板级 USER_WS2812_SEGMENT_1_LEN（颗数由板级配置决定）；
 * 每步停留 USER_SEG1_ORDER_TEST_STEP_MS；测完改回 0。
 * ============================================================ */
#define USER_SEG1_ORDER_TEST_ENABLE 0
#if USER_SEG1_ORDER_TEST_ENABLE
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
