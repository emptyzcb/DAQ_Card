#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "modbus_tcp.h"

static uint8_t g_last_rtu_request[MODBUS_TCP_MAX_RTU_ADU_SIZE];
static uint16_t g_last_rtu_request_length;
static uint8_t g_stub_response[MODBUS_TCP_MAX_RTU_ADU_SIZE];
static uint16_t g_stub_response_length;
static unsigned g_handler_calls;

static int expect_true(int condition, const char *message)
{
  if (!condition)
  {
    fprintf(stderr, "FAIL: %s\n", message);
    return 0;
  }
  return 1;
}

uint16_t MODBUS_RTU_Crc16(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xFFFFU;
  uint16_t index;

  for (index = 0U; index < length; index++)
  {
    uint8_t bit;
    crc ^= data[index];
    for (bit = 0U; bit < 8U; bit++)
    {
      crc = ((crc & 1U) != 0U) ? (uint16_t)((crc >> 1) ^ 0xA001U)
                               : (uint16_t)(crc >> 1);
    }
  }
  return crc;
}

uint16_t MODBUS_RTU_HandleRequest(const uint8_t *request,
                                  uint16_t request_length,
                                  uint8_t *response,
                                  uint16_t response_capacity)
{
  g_handler_calls++;
  g_last_rtu_request_length = request_length;
  memcpy(g_last_rtu_request, request, request_length);
  if (response_capacity < g_stub_response_length)
  {
    return 0U;
  }
  memcpy(response, g_stub_response, g_stub_response_length);
  return g_stub_response_length;
}

static void set_stub_response(const uint8_t *without_crc, uint16_t length)
{
  uint16_t crc;

  memcpy(g_stub_response, without_crc, length);
  crc = MODBUS_RTU_Crc16(g_stub_response, length);
  g_stub_response[length] = (uint8_t)crc;
  g_stub_response[length + 1U] = (uint8_t)(crc >> 8);
  g_stub_response_length = (uint16_t)(length + 2U);
}

static int test_peek_handles_fragment_and_coalesced_data(void)
{
  static const uint8_t request[] =
  {
    0x12U, 0x34U, 0x00U, 0x00U, 0x00U, 0x06U,
    0x01U, 0x03U, 0x00U, 0x10U, 0x00U, 0x08U
  };
  uint8_t combined[sizeof(request) * 2U];
  uint16_t adu_length = 0U;

  if (!expect_true(MODBUS_TCP_PeekAduLength(request, 6U, &adu_length) == MODBUS_TCP_NEED_MORE,
                   "six-byte MBAP fragment must wait")) return 0;
  if (!expect_true(MODBUS_TCP_PeekAduLength(request, (uint16_t)sizeof(request), &adu_length) == MODBUS_TCP_ADU_READY,
                   "complete request must be ready")) return 0;
  if (!expect_true(adu_length == sizeof(request), "complete request length must be 12")) return 0;

  memcpy(combined, request, sizeof(request));
  memcpy(combined + sizeof(request), request, sizeof(request));
  adu_length = 0U;
  if (!expect_true(MODBUS_TCP_PeekAduLength(combined, (uint16_t)sizeof(combined), &adu_length) == MODBUS_TCP_ADU_READY,
                   "coalesced requests must expose first ADU")) return 0;
  return expect_true(adu_length == sizeof(request), "coalesced first ADU length must be 12");
}

static int test_peek_rejects_invalid_mbap(void)
{
  uint8_t invalid_protocol[] =
  {
    0x00U, 0x01U, 0x00U, 0x01U, 0x00U, 0x02U, 0x01U, 0x03U
  };
  uint8_t invalid_length[] =
  {
    0x00U, 0x01U, 0x00U, 0x00U, 0x00U, 0x01U, 0x01U
  };
  uint16_t adu_length = 0U;

  if (!expect_true(MODBUS_TCP_PeekAduLength(invalid_protocol, sizeof(invalid_protocol), &adu_length) == MODBUS_TCP_INVALID_ADU,
                   "non-zero protocol id must be rejected")) return 0;
  return expect_true(MODBUS_TCP_PeekAduLength(invalid_length, sizeof(invalid_length), &adu_length) == MODBUS_TCP_INVALID_ADU,
                     "MBAP length below unit+function must be rejected");
}

static int test_handle_converts_read_request_and_response(void)
{
  static const uint8_t request[] =
  {
    0x12U, 0x34U, 0x00U, 0x00U, 0x00U, 0x06U,
    0x01U, 0x03U, 0x00U, 0x10U, 0x00U, 0x01U
  };
  static const uint8_t rtu_response[] = { 0x01U, 0x03U, 0x02U, 0x12U, 0x34U };
  static const uint8_t expected_tcp[] =
  {
    0x12U, 0x34U, 0x00U, 0x00U, 0x00U, 0x05U,
    0x01U, 0x03U, 0x02U, 0x12U, 0x34U
  };
  uint8_t response[MODBUS_TCP_MAX_ADU_SIZE];
  uint16_t response_length;
  uint16_t crc;

  set_stub_response(rtu_response, sizeof(rtu_response));
  g_handler_calls = 0U;
  response_length = MODBUS_TCP_HandleAdu(request, sizeof(request), response, sizeof(response));

  if (!expect_true(g_handler_calls == 1U, "read request must reach RTU handler once")) return 0;
  if (!expect_true(g_last_rtu_request_length == 8U, "read RTU request must include CRC")) return 0;
  if (!expect_true(memcmp(g_last_rtu_request, "\x01\x03\x00\x10\x00\x01", 6U) == 0,
                   "read RTU request payload mismatch")) return 0;
  crc = MODBUS_RTU_Crc16(g_last_rtu_request, 6U);
  if (!expect_true(g_last_rtu_request[6] == (uint8_t)crc && g_last_rtu_request[7] == (uint8_t)(crc >> 8),
                   "read RTU CRC mismatch")) return 0;
  if (!expect_true(response_length == sizeof(expected_tcp), "read TCP response length mismatch")) return 0;
  return expect_true(memcmp(response, expected_tcp, sizeof(expected_tcp)) == 0,
                     "read TCP response bytes mismatch");
}

static int test_handle_converts_write_and_custom_responses(void)
{
  static const uint8_t write_request[] =
  {
    0x00U, 0x07U, 0x00U, 0x00U, 0x00U, 0x06U,
    0x01U, 0x06U, 0x00U, 0x05U, 0xA5U, 0x5AU
  };
  static const uint8_t write_rtu[] = { 0x01U, 0x06U, 0x00U, 0x05U, 0xA5U, 0x5AU };
  static const uint8_t custom_request[] =
  {
    0x00U, 0x08U, 0x00U, 0x00U, 0x00U, 0x03U,
    0x01U, 0x41U, 0x01U
  };
  static const uint8_t custom_rtu[] = { 0x01U, 0x41U, 0x01U, 0x00U };
  uint8_t response[MODBUS_TCP_MAX_ADU_SIZE];
  uint16_t length;

  set_stub_response(write_rtu, sizeof(write_rtu));
  length = MODBUS_TCP_HandleAdu(write_request, sizeof(write_request), response, sizeof(response));
  if (!expect_true(length == 12U, "write response must be a 12-byte Modbus TCP ADU")) return 0;
  if (!expect_true(response[1] == 0x07U && response[5] == 0x06U && response[7] == 0x06U,
                   "write response MBAP/function mismatch")) return 0;

  set_stub_response(custom_rtu, sizeof(custom_rtu));
  length = MODBUS_TCP_HandleAdu(custom_request, sizeof(custom_request), response, sizeof(response));
  if (!expect_true(length == 10U, "custom response length mismatch")) return 0;
  return expect_true(response[1] == 0x08U && response[7] == 0x41U && response[8] == 0x01U && response[9] == 0x00U,
                     "custom response transaction/function mismatch");
}

int main(void)
{
  int ok = 1;

  ok &= test_peek_handles_fragment_and_coalesced_data();
  ok &= test_peek_rejects_invalid_mbap();
  ok &= test_handle_converts_read_request_and_response();
  ok &= test_handle_converts_write_and_custom_responses();

  if (!ok)
  {
    return 1;
  }
  puts("PASS: Modbus TCP transport tests");
  return 0;
}
