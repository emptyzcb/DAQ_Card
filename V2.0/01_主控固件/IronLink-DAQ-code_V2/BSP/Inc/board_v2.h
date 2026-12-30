#ifndef BOARD_V2_H
#define BOARD_V2_H

/* A single build switch keeps the modem, its settings and UART4 dormant. */
#ifndef BOARD_V2_ENABLE_CELLULAR
#define BOARD_V2_ENABLE_CELLULAR 0U
#endif

#define BOARD_FW_MAJOR 2
#define BOARD_FW_MINOR 0
#define BOARD_FW_PATCH 5
#define BOARD_FW_STRING_INNER(x) #x
#define BOARD_FW_STRING(x) BOARD_FW_STRING_INNER(x)
#define BOARD_FW_VERSION "V" BOARD_FW_STRING(BOARD_FW_MAJOR) "." \
                         BOARD_FW_STRING(BOARD_FW_MINOR) "." BOARD_FW_STRING(BOARD_FW_PATCH)

/* Public wire format. Absent slots remain zero for legacy IOCF projects. */
#define BOARD_V2_ID                 0x0200U
#define BOARD_V2_OUTPUT_MASK        0x0033U /* R1 R2 - - T1 T2 - - */
#define BOARD_V2_ANALOG_MASK        0x003FU /* I1 I2 RF1 RF2 RF3 RF4 - - */
#define BOARD_V2_VREF_MV            3300U
#define BOARD_V2_MV_PER_MA          155U /* 6.2 ohm x INA190A1 gain 25 */

#endif
