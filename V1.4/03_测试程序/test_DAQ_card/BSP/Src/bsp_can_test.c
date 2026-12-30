#include "bsp_can_test.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "bsp_console.h"
#include "fdcan.h"
#include "main.h"

#define CAN_TEST_TX_STANDARD_ID       0x123U
#define CAN_TEST_REQUEST_STANDARD_ID  0x321U
#define CAN_TEST_RESPONSE_STANDARD_ID 0x322U
#define CAN_TEST_TX_PERIOD_MS         1000U
#define CAN_TEST_STATUS_PERIOD_MS     1000U
#define CAN_TEST_LED_FAST_MS          100U
#define CAN_TEST_LED_SLOW_MS          500U
#define CAN_TEST_TX_FIFO_DEPTH        8U

static void can_test_console_printf(const char *format, ...)
{
  char line[256];
  va_list args;
  int length;

  va_start(args, format);
  length = vsnprintf(line, sizeof(line), format, args);
  va_end(args);

  if (length <= 0)
  {
    return;
  }

  if (length >= (int)sizeof(line))
  {
    length = (int)sizeof(line) - 1;
  }

  (void)BSP_CONSOLE_Write((const uint8_t *)line, (uint16_t)length);
}

static void can_test_led_init(void)
{
  GPIO_InitTypeDef gpio = {0};

  __HAL_RCC_GPIOA_CLK_ENABLE();
  gpio.Pin = PA0_LED_Pin;
  gpio.Mode = GPIO_MODE_OUTPUT_PP;
  gpio.Pull = GPIO_NOPULL;
  gpio.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(PA0_LED_GPIO_Port, &gpio);
  HAL_GPIO_WritePin(PA0_LED_GPIO_Port, PA0_LED_Pin, PA0_LED_OFF);
}

static HAL_StatusTypeDef can_test_start(void)
{
  FDCAN_FilterTypeDef filter = {0};

  filter.IdType = FDCAN_STANDARD_ID;
  filter.FilterIndex = 0U;
  filter.FilterType = FDCAN_FILTER_MASK;
  filter.FilterConfig = FDCAN_FILTER_TO_RXFIFO0;
  filter.FilterID1 = 0U;
  filter.FilterID2 = 0U;
  if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK)
  {
    return HAL_ERROR;
  }

  filter.IdType = FDCAN_EXTENDED_ID;
  filter.FilterIndex = 0U;
  if (HAL_FDCAN_ConfigFilter(&hfdcan1, &filter) != HAL_OK)
  {
    return HAL_ERROR;
  }

  if (HAL_FDCAN_ConfigGlobalFilter(&hfdcan1,
                                   FDCAN_ACCEPT_IN_RX_FIFO0,
                                   FDCAN_ACCEPT_IN_RX_FIFO0,
                                   FDCAN_REJECT_REMOTE,
                                   FDCAN_REJECT_REMOTE) != HAL_OK)
  {
    return HAL_ERROR;
  }

  return HAL_FDCAN_Start(&hfdcan1);
}

static HAL_StatusTypeDef can_test_send(uint32_t sequence)
{
  FDCAN_TxHeaderTypeDef header = {0};
  uint8_t data[8];

  header.Identifier = CAN_TEST_TX_STANDARD_ID;
  header.IdType = FDCAN_STANDARD_ID;
  header.TxFrameType = FDCAN_DATA_FRAME;
  header.DataLength = FDCAN_DLC_BYTES_8;
  header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  header.BitRateSwitch = FDCAN_BRS_OFF;
  header.FDFormat = FDCAN_CLASSIC_CAN;
  header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  header.MessageMarker = 0U;

  data[0] = 'C';
  data[1] = 'A';
  data[2] = 'N';
  data[3] = 0x01U;
  data[4] = (uint8_t)(sequence >> 24);
  data[5] = (uint8_t)(sequence >> 16);
  data[6] = (uint8_t)(sequence >> 8);
  data[7] = (uint8_t)sequence;

  return HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &header, data);
}

static uint32_t can_test_length_to_dlc(uint8_t length)
{
  static const uint32_t dlc_table[9] =
  {
    FDCAN_DLC_BYTES_0,
    FDCAN_DLC_BYTES_1,
    FDCAN_DLC_BYTES_2,
    FDCAN_DLC_BYTES_3,
    FDCAN_DLC_BYTES_4,
    FDCAN_DLC_BYTES_5,
    FDCAN_DLC_BYTES_6,
    FDCAN_DLC_BYTES_7,
    FDCAN_DLC_BYTES_8
  };

  return dlc_table[(length <= 8U) ? length : 8U];
}

/*
 * PCAN-View sends a standard 0x321 request. The board replies on 0x322 and
 * copies the complete payload so both physical-bus directions are verified.
 */
static HAL_StatusTypeDef can_test_send_response(const uint8_t *data,
                                                uint8_t length)
{
  FDCAN_TxHeaderTypeDef header = {0};

  header.Identifier = CAN_TEST_RESPONSE_STANDARD_ID;
  header.IdType = FDCAN_STANDARD_ID;
  header.TxFrameType = FDCAN_DATA_FRAME;
  header.DataLength = can_test_length_to_dlc(length);
  header.ErrorStateIndicator = FDCAN_ESI_ACTIVE;
  header.BitRateSwitch = FDCAN_BRS_OFF;
  header.FDFormat = FDCAN_CLASSIC_CAN;
  header.TxEventFifoControl = FDCAN_NO_TX_EVENTS;
  header.MessageMarker = 0U;

  return HAL_FDCAN_AddMessageToTxFifoQ(&hfdcan1, &header, data);
}

static uint8_t can_test_dlc_to_length(uint32_t dlc)
{
  switch (dlc)
  {
    case FDCAN_DLC_BYTES_0: return 0U;
    case FDCAN_DLC_BYTES_1: return 1U;
    case FDCAN_DLC_BYTES_2: return 2U;
    case FDCAN_DLC_BYTES_3: return 3U;
    case FDCAN_DLC_BYTES_4: return 4U;
    case FDCAN_DLC_BYTES_5: return 5U;
    case FDCAN_DLC_BYTES_6: return 6U;
    case FDCAN_DLC_BYTES_7: return 7U;
    case FDCAN_DLC_BYTES_8: return 8U;
    default: return 8U;
  }
}

static void can_test_receive_all(uint32_t *rx_count,
                                 uint32_t *request_count,
                                 uint32_t *response_ok_count,
                                 uint32_t *response_fail_count)
{
  while (HAL_FDCAN_GetRxFifoFillLevel(&hfdcan1, FDCAN_RX_FIFO0) > 0U)
  {
    FDCAN_RxHeaderTypeDef header = {0};
    uint8_t data[8] = {0};
    uint8_t length;
    uint8_t index;

    if (HAL_FDCAN_GetRxMessage(&hfdcan1, FDCAN_RX_FIFO0,
                               &header, data) != HAL_OK)
    {
      can_test_console_printf("[CAN1] RX read failed, HAL=0x%08lX\r\n",
                              (unsigned long)HAL_FDCAN_GetError(&hfdcan1));
      return;
    }

    length = can_test_dlc_to_length(header.DataLength);
    (*rx_count)++;
    can_test_console_printf("[CAN1] RX #%lu %s ID=0x%08lX DLC=%u DATA=",
                            (unsigned long)*rx_count,
                            (header.IdType == FDCAN_STANDARD_ID) ? "STD" : "EXT",
                            (unsigned long)header.Identifier,
                            (unsigned int)length);
    for (index = 0U; index < length; index++)
    {
      can_test_console_printf("%02X%s", data[index],
                              (index + 1U < length) ? " " : "");
    }
    can_test_console_printf("\r\n");

    if ((header.IdType == FDCAN_STANDARD_ID) &&
        (header.RxFrameType == FDCAN_DATA_FRAME) &&
        (header.Identifier == CAN_TEST_REQUEST_STANDARD_ID))
    {
      (*request_count)++;
      if (can_test_send_response(data, length) == HAL_OK)
      {
        (*response_ok_count)++;
        can_test_console_printf(
          "[CAN1] RESPONSE_OK #%lu ID=0x%03X DLC=%u\r\n",
          (unsigned long)*response_ok_count,
          CAN_TEST_RESPONSE_STANDARD_ID,
          (unsigned int)length);
      }
      else
      {
        (*response_fail_count)++;
        can_test_console_printf(
          "[CAN1] RESPONSE_FAIL #%lu HAL=0x%08lX\r\n",
          (unsigned long)*response_fail_count,
          (unsigned long)HAL_FDCAN_GetError(&hfdcan1));
      }
    }
  }
}

void BSP_CAN_Diagnostic_Run(void)
{
  uint32_t sequence = 0U;
  uint32_t rx_count = 0U;
  uint32_t tx_ack_count = 0U;
  uint32_t request_count = 0U;
  uint32_t response_ok_count = 0U;
  uint32_t response_fail_count = 0U;
  uint32_t last_tx_ms = 0U;
  uint32_t last_status_ms = 0U;
  uint32_t last_led_ms = 0U;
  uint8_t tx_pending = 0U;
  GPIO_PinState led_state = PA0_LED_OFF;

  BSP_CONSOLE_Init();
  can_test_led_init();

  can_test_console_printf("\r\n[CAN1] standalone physical-bus test\r\n");
  can_test_console_printf("[CAN1] pins: RX=PD0 TX=PD1, Classic CAN 500 kbit/s\r\n");
  can_test_console_printf("[CAN1] TX: STD ID=0x%03X DLC=8 every %lu ms\r\n",
                          CAN_TEST_TX_STANDARD_ID,
                          (unsigned long)CAN_TEST_TX_PERIOD_MS);
  can_test_console_printf("[CAN1] mode: NORMAL; connect CANH/CANL and CAN_GND to a 500 kbit/s adapter\r\n");
  can_test_console_printf(
    "[CAN1] PCAN request: STD ID=0x%03X -> response ID=0x%03X, payload echoed\r\n",
    CAN_TEST_REQUEST_STANDARD_ID,
    CAN_TEST_RESPONSE_STANDARD_ID);
  can_test_console_printf("[CAN1] termination: approximately 60 ohm between CANH and CANL with power off\r\n");

  if (can_test_start() != HAL_OK)
  {
    can_test_console_printf("[CAN1] START FAILED, HAL=0x%08lX\r\n",
                            (unsigned long)HAL_FDCAN_GetError(&hfdcan1));
    for (;;)
    {
      HAL_GPIO_TogglePin(PA0_LED_GPIO_Port, PA0_LED_Pin);
      HAL_Delay(CAN_TEST_LED_FAST_MS);
    }
  }

  can_test_console_printf("[CAN1] controller started\r\n");

  for (;;)
  {
    FDCAN_ProtocolStatusTypeDef protocol = {0};
    FDCAN_ErrorCountersTypeDef counters = {0};
    uint32_t now = HAL_GetTick();
    uint32_t free_level = HAL_FDCAN_GetTxFifoFreeLevel(&hfdcan1);
    uint32_t led_period;

    can_test_receive_all(&rx_count,
                         &request_count,
                         &response_ok_count,
                         &response_fail_count);

    /* 正常模式下，报文只有被总线上的另一个节点ACK后才会离开发送FIFO。 */
    if ((tx_pending != 0U) && (free_level == CAN_TEST_TX_FIFO_DEPTH))
    {
      tx_pending = 0U;
      tx_ack_count++;
      can_test_console_printf("[CAN1] TX ACK #%lu\r\n",
                              (unsigned long)tx_ack_count);
    }

    if (((uint32_t)(now - last_tx_ms) >= CAN_TEST_TX_PERIOD_MS) &&
        (free_level == CAN_TEST_TX_FIFO_DEPTH))
    {
      sequence++;
      if (can_test_send(sequence) == HAL_OK)
      {
        tx_pending = 1U;
        can_test_console_printf("[CAN1] TX queued #%lu ID=0x%03X\r\n",
                                (unsigned long)sequence,
                                CAN_TEST_TX_STANDARD_ID);
      }
      else
      {
        can_test_console_printf("[CAN1] TX queue failed, HAL=0x%08lX\r\n",
                                (unsigned long)HAL_FDCAN_GetError(&hfdcan1));
      }
      last_tx_ms = now;
    }

    (void)HAL_FDCAN_GetProtocolStatus(&hfdcan1, &protocol);
    (void)HAL_FDCAN_GetErrorCounters(&hfdcan1, &counters);

    if ((uint32_t)(now - last_status_ms) >= CAN_TEST_STATUS_PERIOD_MS)
    {
      can_test_console_printf(
        "[CAN1] STATUS TX_ACK=%lu RX=%lu REQUEST=%lu RESPONSE_OK=%lu RESPONSE_FAIL=%lu TEC=%lu REC=%lu LEC=%lu WARN=%lu PASSIVE=%lu BUS_OFF=%lu FIFO_FREE=%lu\r\n",
        (unsigned long)tx_ack_count,
        (unsigned long)rx_count,
        (unsigned long)request_count,
        (unsigned long)response_ok_count,
        (unsigned long)response_fail_count,
        (unsigned long)counters.TxErrorCnt,
        (unsigned long)counters.RxErrorCnt,
        (unsigned long)protocol.LastErrorCode,
        (unsigned long)protocol.Warning,
        (unsigned long)protocol.ErrorPassive,
        (unsigned long)protocol.BusOff,
        (unsigned long)free_level);
      last_status_ms = now;
    }

    led_period = ((protocol.BusOff != 0U) ||
                  (protocol.ErrorPassive != 0U) ||
                  (counters.TxErrorCnt != 0U)) ?
                 CAN_TEST_LED_FAST_MS : CAN_TEST_LED_SLOW_MS;
    if ((uint32_t)(now - last_led_ms) >= led_period)
    {
      led_state = (led_state == PA0_LED_ON) ? PA0_LED_OFF : PA0_LED_ON;
      HAL_GPIO_WritePin(PA0_LED_GPIO_Port, PA0_LED_Pin, led_state);
      last_led_ms = now;
    }

    HAL_Delay(1U);
  }
}
