#include "bsp_w25q128.h"

#include <stdio.h>

#include "board_pins.h"
#include "bsp_console.h"
#include "stm32h7xx_hal.h"

#define W25Q128_CMD_RESET_ENABLE         0x66U
#define W25Q128_CMD_RESET_DEVICE         0x99U
#define W25Q128_CMD_RELEASE_POWER_DOWN   0xABU
#define W25Q128_CMD_READ_JEDEC_ID        0x9FU
#define W25Q128_CMD_READ_STATUS_1        0x05U

#define W25Q128_MANUFACTURER_ID          0xEFU
#define W25Q128_MEMORY_TYPE              0x40U
#define W25Q128_CAPACITY_ID              0x18U

static QSPI_HandleTypeDef g_w25q128_qspi;

static void w25q128_led_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
  gpio.Pin = GPIO_PIN_0;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(GPIOA, &gpio);
}

static void w25q128_led_show_result(uint8_t success)
{
  uint8_t index;

  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
  if (success == 0U)
  {
    HAL_Delay(1000U);
    return;
  }

  for (index = 0U; index < 2U; index++)
  {
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
    HAL_Delay(100U);
    HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
    HAL_Delay(100U);
  }

  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_SET);
  HAL_Delay(500U);
  HAL_GPIO_WritePin(GPIOA, GPIO_PIN_0, GPIO_PIN_RESET);
  HAL_Delay(500U);
}

static HAL_StatusTypeDef w25q128_qspi_init(void)
{
  g_w25q128_qspi.Instance = QUADSPI;
  g_w25q128_qspi.Init.ClockPrescaler = 9U;
  g_w25q128_qspi.Init.FifoThreshold = 4U;
  g_w25q128_qspi.Init.SampleShifting = QSPI_SAMPLE_SHIFTING_HALFCYCLE;
  g_w25q128_qspi.Init.FlashSize = 23U;
  g_w25q128_qspi.Init.ChipSelectHighTime = QSPI_CS_HIGH_TIME_2_CYCLE;
  g_w25q128_qspi.Init.ClockMode = QSPI_CLOCK_MODE_0;
  g_w25q128_qspi.Init.FlashID = QSPI_FLASH_ID_1;
  g_w25q128_qspi.Init.DualFlash = QSPI_DUALFLASH_DISABLE;

  return HAL_QSPI_Init(&g_w25q128_qspi);
}

static HAL_StatusTypeDef w25q128_send_instruction(uint8_t instruction)
{
  QSPI_CommandTypeDef command = {0};

  command.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  command.Instruction = instruction;
  command.AddressMode = QSPI_ADDRESS_NONE;
  command.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  command.DataMode = QSPI_DATA_NONE;
  command.DummyCycles = 0U;
  command.DdrMode = QSPI_DDR_MODE_DISABLE;
  command.DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY;
  command.SIOOMode = QSPI_SIOO_INST_EVERY_CMD;

  return HAL_QSPI_Command(&g_w25q128_qspi, &command, 100U);
}

static HAL_StatusTypeDef w25q128_read(uint8_t instruction,
                                     uint8_t *data,
                                     uint32_t length)
{
  QSPI_CommandTypeDef command = {0};
  HAL_StatusTypeDef status;

  command.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  command.Instruction = instruction;
  command.AddressMode = QSPI_ADDRESS_NONE;
  command.AlternateByteMode = QSPI_ALTERNATE_BYTES_NONE;
  command.DataMode = QSPI_DATA_1_LINE;
  command.NbData = length;
  command.DummyCycles = 0U;
  command.DdrMode = QSPI_DDR_MODE_DISABLE;
  command.DdrHoldHalfCycle = QSPI_DDR_HHC_ANALOG_DELAY;
  command.SIOOMode = QSPI_SIOO_INST_EVERY_CMD;

  status = HAL_QSPI_Command(&g_w25q128_qspi, &command, 100U);
  if (status != HAL_OK)
  {
    return status;
  }

  return HAL_QSPI_Receive(&g_w25q128_qspi, data, 100U);
}

void HAL_QSPI_MspInit(QSPI_HandleTypeDef *hqspi)
{
  GPIO_InitTypeDef gpio = {0};

  if ((hqspi == NULL) || (hqspi->Instance != QUADSPI))
  {
    return;
  }

  __HAL_RCC_QSPI_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOE_CLK_ENABLE();

  gpio.Mode = GPIO_MODE_AF_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_VERY_HIGH;

  gpio.Pin = BOARD_QSPI_CLK_Pin;
  gpio.Alternate = GPIO_AF9_QUADSPI;
  HAL_GPIO_Init(BOARD_QSPI_CLK_GPIO_Port, &gpio);

  gpio.Pin = BOARD_QSPI_BK1_NCS_Pin;
  gpio.Pull = GPIO_PULLUP;
  gpio.Alternate = GPIO_AF10_QUADSPI;
  HAL_GPIO_Init(BOARD_QSPI_BK1_NCS_GPIO_Port, &gpio);

  gpio.Pin = BOARD_QSPI_BK1_IO0_Pin | BOARD_QSPI_BK1_IO1_Pin |
             BOARD_QSPI_BK1_IO3_Pin;
  gpio.Pull = GPIO_NOPULL;
  gpio.Alternate = GPIO_AF9_QUADSPI;
  HAL_GPIO_Init(GPIOD, &gpio);

  gpio.Pin = BOARD_QSPI_BK1_IO2_Pin;
  gpio.Pull = GPIO_PULLUP;
  gpio.Alternate = GPIO_AF9_QUADSPI;
  HAL_GPIO_Init(BOARD_QSPI_BK1_IO2_GPIO_Port, &gpio);
}

void BSP_W25Q128_Diagnostic_Run(void)
{
  uint8_t jedec_id[3] = {0};
  uint8_t status_register = 0U;
  HAL_StatusTypeDef init_status;
  HAL_StatusTypeDef id_status;
  HAL_StatusTypeDef register_status;
  uint8_t success;
  char line[192];
  int length;

  BSP_CONSOLE_Init();
  w25q128_led_init();

  (void)BSP_CONSOLE_Write((const uint8_t *)
    "\r\n[W25Q128] standalone non-destructive QSPI communication test\r\n"
    "[W25Q128] pins: NCS=PB6 CLK=PB2 IO0=PD11 IO1=PD12 IO2=PE2 IO3=PD13\r\n",
    (uint16_t)(sizeof("\r\n[W25Q128] standalone non-destructive QSPI communication test\r\n"
                     "[W25Q128] pins: NCS=PB6 CLK=PB2 IO0=PD11 IO1=PD12 IO2=PE2 IO3=PD13\r\n") - 1U));

  init_status = w25q128_qspi_init();
  if (init_status == HAL_OK)
  {
    (void)w25q128_send_instruction(W25Q128_CMD_RELEASE_POWER_DOWN);
    HAL_Delay(1U);
    (void)w25q128_send_instruction(W25Q128_CMD_RESET_ENABLE);
    (void)w25q128_send_instruction(W25Q128_CMD_RESET_DEVICE);
    HAL_Delay(1U);
  }

  for (;;)
  {
    id_status = (init_status == HAL_OK) ?
                w25q128_read(W25Q128_CMD_READ_JEDEC_ID, jedec_id,
                             sizeof(jedec_id)) : HAL_ERROR;
    register_status = (init_status == HAL_OK) ?
                      w25q128_read(W25Q128_CMD_READ_STATUS_1,
                                   &status_register, 1U) : HAL_ERROR;

    success = ((id_status == HAL_OK) && (register_status == HAL_OK) &&
               (jedec_id[0] == W25Q128_MANUFACTURER_ID) &&
               (jedec_id[1] == W25Q128_MEMORY_TYPE) &&
               (jedec_id[2] == W25Q128_CAPACITY_ID)) ? 1U : 0U;

    length = snprintf(line, sizeof(line),
                      "[W25Q128] JEDEC=%02X %02X %02X SR1=0x%02X "
                      "HAL(init/id/sr)=%u/%u/%u RESULT=%s\r\n",
                      jedec_id[0], jedec_id[1], jedec_id[2],
                      status_register,
                      (unsigned int)init_status,
                      (unsigned int)id_status,
                      (unsigned int)register_status,
                      (success != 0U) ? "PASS" : "FAIL");
    if ((length > 0) && (length < (int)sizeof(line)))
    {
      (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
    }

    w25q128_led_show_result(success);
  }
}
