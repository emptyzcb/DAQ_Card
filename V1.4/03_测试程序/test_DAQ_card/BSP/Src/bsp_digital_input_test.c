#include "bsp_digital_input_test.h"

#include <stdio.h>

#include "bsp_console.h"
#include "bsp_digital_io.h"
#include "main.h"

#define DIGITAL_INPUT_TEST_CHANNEL_COUNT  8U
#define DIGITAL_INPUT_TEST_SCAN_MS        10U
#define DIGITAL_INPUT_TEST_DEBOUNCE_MS    30U
#define DIGITAL_INPUT_TEST_REPORT_MS      1000U

typedef struct
{
  const char *channel_name;
  const char *mcu_pin_name;
  BSP_DIGITAL_IO_Input input;
} DIGITAL_INPUT_TEST_Channel;

static const DIGITAL_INPUT_TEST_Channel digital_input_channels[DIGITAL_INPUT_TEST_CHANNEL_COUNT] =
{
  /* 板上端子从左到右，对应原理图连接器P3从下到上。 */
  { "IN1", "PA15", BSP_DIGITAL_IO_INPUT_4 }, /* X4 */
  { "IN2", "PD10", BSP_DIGITAL_IO_INPUT_3 }, /* X3 */
  { "IN3", "PB7",  BSP_DIGITAL_IO_INPUT_2 }, /* X2 */
  { "IN4", "PE9",  BSP_DIGITAL_IO_INPUT_1 }, /* X1 */
  { "IN5", "PE8",  BSP_DIGITAL_IO_INPUT_8 }, /* X8 */
  { "IN6", "PB1",  BSP_DIGITAL_IO_INPUT_7 }, /* X7 */
  { "IN7", "PB0",  BSP_DIGITAL_IO_INPUT_6 }, /* X6 */
  { "IN8", "PC0",  BSP_DIGITAL_IO_INPUT_5 }  /* X5 */
};

/* 原始电平诊断：MCU引脚读到高电平置1，读到低电平置0。 */
static uint16_t digital_input_read_high_mask(void)
{
  uint16_t mask = 0U;
  uint32_t index;

  for (index = 0U; index < DIGITAL_INPUT_TEST_CHANNEL_COUNT; index++)
  {
    if (BSP_DIGITAL_IO_ReadInputRaw(digital_input_channels[index].input) == GPIO_PIN_SET)
    {
      mask |= (uint16_t)(1UL << index);
    }
  }

  return mask;
}

static void digital_input_report_mask(uint16_t active_mask)
{
  char line[12];
  int length;

  length = snprintf(line, sizeof(line), "%u%u%u%u %u%u%u%u\r\n",
                    (unsigned int)((active_mask >> 7) & 1U),
                    (unsigned int)((active_mask >> 6) & 1U),
                    (unsigned int)((active_mask >> 5) & 1U),
                    (unsigned int)((active_mask >> 4) & 1U),
                    (unsigned int)((active_mask >> 3) & 1U),
                    (unsigned int)((active_mask >> 2) & 1U),
                    (unsigned int)((active_mask >> 1) & 1U),
                    (unsigned int)(active_mask & 1U));
  if (length > 0)
  {
    (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
  }
}

void BSP_DIGITAL_INPUT_Diagnostic_Run(void)
{
  uint16_t stable_mask;
  uint16_t candidate_mask;
  uint32_t candidate_since_ms;
  uint32_t last_report_ms;

  BSP_CONSOLE_Init();
  BSP_DIGITAL_IO_Init();
  BSP_DIGITAL_IO_AllOutputsOff();

  stable_mask = digital_input_read_high_mask();
  candidate_mask = stable_mask;
  candidate_since_ms = HAL_GetTick();
  last_report_ms = candidate_since_ms;

  for (;;)
  {
    uint16_t raw_mask = digital_input_read_high_mask();
    uint32_t now_ms = HAL_GetTick();

    if (raw_mask != candidate_mask)
    {
      candidate_mask = raw_mask;
      candidate_since_ms = now_ms;
    }
    else if ((candidate_mask != stable_mask) &&
             ((uint32_t)(now_ms - candidate_since_ms) >= DIGITAL_INPUT_TEST_DEBOUNCE_MS))
    {
      stable_mask = candidate_mask;
    }

    if ((uint32_t)(now_ms - last_report_ms) >= DIGITAL_INPUT_TEST_REPORT_MS)
    {
      digital_input_report_mask(stable_mask);
      last_report_ms = now_ms;
    }

    HAL_Delay(DIGITAL_INPUT_TEST_SCAN_MS);
  }
}
