/**
 * @file    uart_cmd.h
 * @brief   主控 UART 串口协议命令码定义（MT2110 灯控从板）
 * @depend  无
 *
 * 帧格式：EA | LEN | CMD | DATA[0..LEN-2] | CRC
 *   - EA   帧头（UART_FRAME_HEAD）
 *   - LEN  1 + DATA 字节数
 *   - CMD  顶层命令码（本文件 UART_CMD_*）
 *   - CRC  EA 到最后一个 DATA 的累加和低 8 位
 *
 * 方向：
 *   主控 -> 灯控：能量帧（0x04）、灯控命令（0x05）、状态灯命令（0x01）
 *   灯控 -> 主控：433 键值上报（0x03）、能量传输请求（0x06）
 *   灯控命令（0x05）双向复用：灯控上报配对成功（0x05 0x12）、白光开关状态
 *   （0x05 0x16）、白光级数状态（0x05 0x17）
 *
 * 完整命令说明见 docs/reference/串口协议.md；改命令码时文档同步改。
 */
#ifndef __UART_CMD_H__
#define __UART_CMD_H__

/* --------------------------------------------------------------------------
 * 帧头
 * -------------------------------------------------------------------------- */
#define UART_FRAME_HEAD (0xEA) /* 所有串口帧的第一个字节 */

/* --------------------------------------------------------------------------
 * 主控 -> 灯控：顶层命令码
 * -------------------------------------------------------------------------- */
#define UART_CMD_ENERGY_FRAME (0x04) /* 能量帧：DATA=hi,lo（16 位大端） */
#define UART_CMD_LED_CONTROL (0x05)  /* 灯控命令：DATA[0]=子命令 */
#define UART_CMD_STATUS_LED (0x01)   /* 状态灯命令：DATA[0]=状态子命令 */

/* --------------------------------------------------------------------------
 * 灯控 -> 主控：顶层命令码
 * -------------------------------------------------------------------------- */
#define UART_CMD_KEY_REPORT (0x03)     /* 433 键值上报：DATA[0]=键值 */
#define UART_CMD_ENERGY_REQUEST (0x06) /* 能量传输请求：DATA[0]=01/00 */

/* 能量传输请求值（0x06 的 DATA[0]） */
#define UART_ENERGY_REQUEST_OFF (0x00) /* 关闭能量传输，主控可停发能量帧 */
#define UART_ENERGY_REQUEST_ON (0x01)  /* 开启能量传输，主控持续发能量帧 */

/* --------------------------------------------------------------------------
 * 灯控命令（0x05）子命令码：主控 -> 灯控
 * -------------------------------------------------------------------------- */
/* 段落说明（MT2110 两路幻彩）：
 *   段1 = LEDC0 那一路（PA7）：当前跑七配色频谱动画，关闭七配色频谱动画开关
 *         （USER_SEG1_ANIM_ENABLE）时回退旧版频谱；
 *   段2 = LEDC1 那一路（PA8）：情景/静态/音乐。
 *   SHORT_/LONG_ 宏前缀沿用旧名，仅作标识符，不代表灯带长度；每段颗数由板级
 *   USER_WS2812_SEGMENT_*_LEN 决定（可按灯板修改），不在注释里写死。 */
#define UART_LED_SUBCMD_RESET (0x00)           /* 恢复默认灯光 */
#define UART_LED_SUBCMD_FORCE_ON (0x01)        /* 强制开幻彩（段1+段2） */
#define UART_LED_SUBCMD_FORCE_OFF (0x02)       /* 强制关幻彩（段1+段2） */
#define UART_LED_SUBCMD_TOGGLE_ALL (0x03)      /* 幻彩总开关切换（段1+段2） */
#define UART_LED_SUBCMD_RGB_ON (0x04)          /* 开七彩（段0） */
#define UART_LED_SUBCMD_RGB_OFF (0x05)         /* 关七彩（段0） */
#define UART_LED_SUBCMD_RGB_TOGGLE (0x06)      /* 七彩开关切换（段0） */
#define UART_LED_SUBCMD_LONG_MODE_NEXT (0x07)  /* 段2模式下一档（全部动态模式循环） */
#define UART_LED_SUBCMD_SPEED_ADJUST (0x08)    /* 速度循环调节（单键） */
#define UART_LED_SUBCMD_SHORT_STYLE_NEXT (0x09) /* 段1频谱下一款 */
#define UART_LED_SUBCMD_BRIGHT_ADJUST (0x0A)   /* 亮度倍率循环调节（单键） */
#define UART_LED_SUBCMD_POWER_OFF (0x0B)       /* 总关机（全局） */
#define UART_LED_SUBCMD_POWER_ON (0x0C)        /* 总开机（全局） */
#define UART_LED_SUBCMD_SELECT_RGB (0x0D)      /* 选择七彩（预留） */
#define UART_LED_SUBCMD_SELECT_SPECTRUM (0x0E) /* 选择幻彩（预留） */
#define UART_LED_SUBCMD_EFFECT_NEXT (0x0F)     /* 段2模式下一档并清定时 */
#define UART_LED_SUBCMD_STATIC_COLOR_NEXT (0x10) /* 段2静态色下一款 */
#define UART_LED_SUBCMD_PAIR_ENTER (0x11)      /* 进入 433 配对（全局） */
#define UART_LED_SUBCMD_WHITE_ON (0x14)        /* 白光开 */
#define UART_LED_SUBCMD_WHITE_OFF (0x15)       /* 白光关 */
#define UART_LED_SUBCMD_WHITE_TOGGLE (0x16)    /* 白光开关切换 */
#define UART_LED_SUBCMD_WHITE_LEVEL_SET (0x17) /* 白光级数设置（1~WHITE_LIGHT_MAX_LEVEL） */
#define UART_LED_SUBCMD_WHITE_LEVEL_DOWN (0x18) /* 白光级数减 */
#define UART_LED_SUBCMD_WHITE_LEVEL_UP (0x19)  /* 白光级数加 */
#define UART_LED_SUBCMD_SHORT_SWITCH (0x40)    /* 段1单独开关切换 */
#define UART_LED_SUBCMD_LONG_SWITCH (0x41)     /* 段2单独开关切换 */
#define UART_LED_SUBCMD_LONG_MODE_PREV (0x42)  /* 段2模式上一档 */
#define UART_LED_SUBCMD_LONG_MODE_FORWARD (0x43) /* 段2模式下一档（前进） */
#define UART_LED_SUBCMD_STATIC_COLOR_PREV (0x44) /* 段2静态色上一款 */
#define UART_LED_SUBCMD_STATIC_COLOR_FORWARD (0x45) /* 段2静态色下一款 */
#define UART_LED_SUBCMD_BRIGHT_UP (0x46)       /* 亮度倍率加 */
#define UART_LED_SUBCMD_BRIGHT_DOWN (0x47)     /* 亮度倍率减 */
#define UART_LED_SUBCMD_SPEED_UP (0x48)        /* 速度加快 */
#define UART_LED_SUBCMD_SPEED_DOWN (0x49)      /* 速度减慢 */

/* --------------------------------------------------------------------------
 * 灯控 -> 主控：灯控命令（0x05）上报子命令码（与主控下发的白光切换 0x16、
 * 白光级数设置 0x17 共用子命令码）
 * -------------------------------------------------------------------------- */
#define UART_LED_RESP_PAIR_SUCCESS (0x12) /* 433 配对成功 */
#define UART_LED_RESP_WHITE_POWER (0x16)  /* 白光开关状态 */
#define UART_LED_RESP_WHITE_LEVEL (0x17)  /* 白光级数状态 */

/* --------------------------------------------------------------------------
 * 状态灯命令（0x01）子命令码：主控 -> 灯控，仅控制段0 RGB
 * -------------------------------------------------------------------------- */
#define UART_STATUS_SUBCMD_STANDBY (0x1D)      /* 待机状态（黄） */
#define UART_STATUS_SUBCMD_BT (0x1E)           /* 蓝牙状态（蓝闪） */
#define UART_STATUS_SUBCMD_BT_HOST (0x1F)      /* 蓝牙主机（蓝紫跳） */
#define UART_STATUS_SUBCMD_BT_SLAVE (0x20)     /* 蓝牙从机（蓝青跳） */
#define UART_STATUS_SUBCMD_USB (0x21)          /* U 盘状态（红） */
#define UART_STATUS_SUBCMD_USB_HOST (0x22)     /* U 盘主机（红闪） */
#define UART_STATUS_SUBCMD_USB_SLAVE (0x23)    /* U 盘从机（红青跳） */
#define UART_STATUS_SUBCMD_AUX (0x24)          /* AUX 状态（绿） */
#define UART_STATUS_SUBCMD_BT_CONNECTED (0x25) /* 蓝牙已连接（蓝） */

#endif /* __UART_CMD_H__ */
