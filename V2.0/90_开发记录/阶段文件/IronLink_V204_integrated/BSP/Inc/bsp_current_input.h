#ifndef BSP_CURRENT_INPUT_H
#define BSP_CURRENT_INPUT_H

#include <stdint.h>
#include "board_v2.h"

typedef struct
{
  uint16_t raw;         /* ADC3, unipolar 16 bit */
  uint16_t mv;          /* voltage at the ADC pin */
  uint16_t ua;
  uint16_t legacy_code; /* equivalent signed +/-10 V code for legacy hosts */
} BSP_CurrentReading;

static inline BSP_CurrentReading BSP_CURRENT_INPUT_Convert(uint16_t code)
{
  BSP_CurrentReading result;
  uint32_t numerator = (uint32_t)code * BOARD_V2_VREF_MV;
  result.raw = code;
  result.mv = (uint16_t)((numerator + 32767U) / 65535U);
  result.ua = (uint16_t)(((uint64_t)numerator * 1000U + 65535U * BOARD_V2_MV_PER_MA / 2U) /
                         (65535U * BOARD_V2_MV_PER_MA));
  result.legacy_code = (uint16_t)(((uint64_t)numerator * 32768U + 327675000U) / 655350000U);
  return result;
}

/* Single writer: call periodically from the acquisition task. */
void BSP_CURRENT_INPUT_Process(void);
/* Copy both channels and check freshness at the same instant. */
int BSP_CURRENT_INPUT_GetPair(BSP_CurrentReading out[2]);
/* Zero-based I1/I2. Invalid or expired readings return 0 and clear *out. */
int BSP_CURRENT_INPUT_Get(uint8_t index, BSP_CurrentReading *out);

#endif
