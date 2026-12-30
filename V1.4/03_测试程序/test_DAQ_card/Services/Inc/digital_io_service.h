#ifndef DIGITAL_IO_SERVICE_H
#define DIGITAL_IO_SERVICE_H

#include <stdint.h>

#include "bsp_digital_io.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 规格书参数：IO 扫描周期 10ms、模式编码稳定 20ms、DI7/DI8 消抖 5ms、频率窗口 100ms */
#define DIGITAL_IO_SERVICE_SCAN_PERIOD_MS   10U
#define DIGITAL_IO_SERVICE_MODE_SETTLE_MS   20U
#define DIGITAL_IO_SERVICE_DEBOUNCE_MS      5U
#define DIGITAL_IO_SERVICE_FREQ_WINDOW_MS   100U

/* 频率档位定义（由字节码虚拟机依据程序内阈值计算，服务层只提供裸数据） */
#define DIGITAL_IO_SERVICE_FREQ_CLASS_NONE     0U  /* 无脉冲/未配置阈值 */
#define DIGITAL_IO_SERVICE_FREQ_CLASS_LOW      1U  /* 低于低频阈值 */
#define DIGITAL_IO_SERVICE_FREQ_CLASS_NORMAL   2U  /* 正常区间 */
#define DIGITAL_IO_SERVICE_FREQ_CLASS_HIGH     3U  /* 高于高频阈值 */
#define DIGITAL_IO_SERVICE_FREQ_CLASS_OVER     4U  /* 超量程（≥规格上限 2000Hz） */

#define DIGITAL_IO_SERVICE_MODE_COUNT          16U
#define DIGITAL_IO_SERVICE_STATUS_PULSE_OK     0x0001U  /* 脉冲计数初始化成功 */

/* 数字 IO 快照，供 DataHub 发布与上位机观测 */
typedef struct
{
  uint32_t seq;                  /* 发布序号 */
  uint32_t timestamp_ms;         /* 快照时间 */
  uint16_t input_mask;           /* 逻辑输入状态（bit0~5 实时，bit6~7 消抖后） */
  uint16_t raw_input_mask;       /* 原始输入电平 */
  uint16_t output_mask;          /* 输出状态 */
  uint16_t di78_stable;          /* DI7/DI8 消抖稳定态（bit6/bit7） */
  uint64_t pulse_count[2];       /* DI1/DI2 累计脉冲（64 位） */
  uint32_t pulse_frequency_hz[2];/* DI1/DI2 最近 100ms 窗口频率 */
  uint32_t last_pulse_age_ms[2]; /* DI1/DI2 距最近一次脉冲的毫秒数 */
  uint8_t  ext_mode;             /* 外部模式编码（DI3~DI6，20ms 稳定确认） */
  uint16_t status_flags;         /* 状态标志位 */
} DIGITAL_IO_SERVICE_Snapshot;

/**
 * @brief 初始化数字 IO：普通输入/输出配置 + 脉冲计数驱动。
 */
void DIGITAL_IO_SERVICE_Init(void);

/**
 * @brief 执行一次 10ms 扫描：更新消抖、模式编码与频率窗口。
 * @return 当前逻辑输入掩码。
 */
uint16_t DIGITAL_IO_SERVICE_ReadInputs(void);

/**
 * @brief 读取原始输入电平掩码（不经过消抖/模式处理）。
 */
uint16_t DIGITAL_IO_SERVICE_ReadRawInputs(void);

/**
 * @brief 读取当前逻辑输入掩码（不触发扫描）。
 */
uint16_t DIGITAL_IO_SERVICE_GetInputMask(void);

uint16_t DIGITAL_IO_SERVICE_GetOutputMask(void);
void DIGITAL_IO_SERVICE_SetOutputMask(uint16_t active_mask);
void DIGITAL_IO_SERVICE_AllOutputsOff(void);

/**
 * @brief 读取脉冲通道累计数。channel：0 = DI1，1 = DI2。
 */
uint64_t DIGITAL_IO_SERVICE_GetPulseCount(uint8_t channel);

/**
 * @brief 读取脉冲通道实时频率（最近 100ms 窗口，单位 Hz）。
 */
uint32_t DIGITAL_IO_SERVICE_GetFrequencyHz(uint8_t channel);

/**
 * @brief 读取距最近一次脉冲的毫秒数，用于无脉冲超时判定。
 */
uint32_t DIGITAL_IO_SERVICE_GetLastPulseAgeMs(uint8_t channel, uint32_t now_ms);

/**
 * @brief 读取外部模式编码（DI3~DI6，20ms 稳定确认后的值，0~15）。
 */
uint8_t DIGITAL_IO_SERVICE_GetExternalMode(void);

/**
 * @brief 获取数字 IO 完整快照（DataHub 发布用）。
 */
void DIGITAL_IO_SERVICE_GetSnapshot(DIGITAL_IO_SERVICE_Snapshot *snapshot);

#ifdef __cplusplus
}
#endif

#endif /* DIGITAL_IO_SERVICE_H */
