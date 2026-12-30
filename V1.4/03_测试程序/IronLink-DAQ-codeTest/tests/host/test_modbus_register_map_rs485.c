#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "datahub.h"
#include "modbus_master.h"
#include "modbus_register_map.h"
#include "rs485_uart.h"
#include "ad7606_service.h"

static DataHubRs485SensorData g_sensor[DATAHUB_RS485_MAX_ITEMS];
static ModbusMasterPollEntry g_staged[MODBUS_MASTER_MAX_ITEMS];
static ModbusMasterPollEntry g_active[MODBUS_MASTER_MAX_ITEMS];
static uint8_t g_staged_count;
static uint8_t g_active_count;
static uint32_t g_generation;

void DataHub_GetAd7606(DataHubAd7606Data *ad7606) { memset(ad7606, 0, sizeof(*ad7606)); }
void DataHub_GetDigitalIo(DataHubDigitalIoData *digital_io) { memset(digital_io, 0, sizeof(*digital_io)); }
void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *sensor)
{
  *sensor = g_sensor[index];
}

void AD7606_SERVICE_GetDiagnostics(AD7606_SERVICE_Diagnostics *diagnostics)
{
  diagnostics->health = 0;
}

void RS485_UART_GetStats(RS485_UART_Stats *stats) { memset(stats, 0, sizeof(*stats)); }
uint8_t DIGITAL_IO_SERVICE_GetExternalMode(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetOutputMask(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetCurrentMode(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetRunState(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetStatusFlags(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetFreqClass(uint8_t channel) { (void)channel; return 0U; }
uint16_t IO_LOGIC_ENGINE_GetAoVoltageMv(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetAoCurrentUa(void) { return 0U; }
void IO_LOGIC_ENGINE_SetRemoteCommand(uint16_t cmd) { (void)cmd; }

int MODBUS_MASTER_StageEntry(uint8_t index, const ModbusMasterPollEntry *entry)
{
  if ((index >= MODBUS_MASTER_MAX_ITEMS) || (entry == NULL)) return 0;
  g_staged[index] = *entry;
  return 1;
}

int MODBUS_MASTER_GetStagedEntry(uint8_t index, ModbusMasterPollEntry *entry)
{
  if ((index >= MODBUS_MASTER_MAX_ITEMS) || (entry == NULL)) return 0;
  *entry = g_staged[index];
  return 1;
}

int MODBUS_MASTER_SetStagedCount(uint8_t count)
{
  if (count > MODBUS_MASTER_MAX_ITEMS) return 0;
  g_staged_count = count;
  return 1;
}

uint8_t MODBUS_MASTER_GetStagedCount(void) { return g_staged_count; }

int MODBUS_MASTER_ApplyStaged(void)
{
  memcpy(g_active, g_staged, sizeof(g_active));
  g_active_count = g_staged_count;
  g_generation++;
  return 1;
}

uint8_t MODBUS_MASTER_GetActiveCount(void) { return g_active_count; }

int MODBUS_MASTER_GetActiveEntry(uint8_t index, ModbusMasterPollEntry *entry)
{
  if ((index >= g_active_count) || (entry == NULL)) return 0;
  *entry = g_active[index];
  return 1;
}

uint32_t MODBUS_MASTER_GetConfigGeneration(void) { return g_generation; }

static void expect_read(uint16_t address, uint16_t expected)
{
  uint16_t value = 0xFFFFU;
  assert(MODBUS_REGISTER_ReadHolding(address, &value) == 1);
  assert(value == expected);
}

static void test_removed_imu_registers(void)
{
  uint16_t value = 0xFFFFU;

  expect_read(0x0000U, 0U);
  expect_read(0x0006U, 0x0003U);
  assert(MODBUS_REGISTER_ReadHolding(0x0020U, &value) == 0);
  assert(MODBUS_REGISTER_ReadHolding(0x0025U, &value) == 0);
  assert(MODBUS_REGISTER_ReadHolding(0x0030U, &value) == 0);
  assert(MODBUS_REGISTER_ReadHolding(0x0032U, &value) == 0);
}

static void write_entry(uint8_t index,
                        uint8_t enabled,
                        uint8_t slave,
                        uint8_t function,
                        uint16_t reg_start,
                        uint16_t quantity,
                        uint16_t interval_ms)
{
  uint16_t base = (uint16_t)(0x0400U + ((uint16_t)index * 6U));

  assert(MODBUS_REGISTER_WriteHolding(base + 0U, enabled) == 1);
  assert(MODBUS_REGISTER_WriteHolding(base + 1U,
                                      (uint16_t)(((uint16_t)function << 8) | slave)) == 1);
  assert(MODBUS_REGISTER_WriteHolding(base + 2U, reg_start) == 1);
  assert(MODBUS_REGISTER_WriteHolding(base + 3U, quantity) == 1);
  assert(MODBUS_REGISTER_WriteHolding(base + 4U, interval_ms) == 1);
}

static void test_staging_configuration_and_apply(void)
{
  write_entry(0U, 1U, 7U, MODBUS_MASTER_FUNCTION_INPUT, 0x1234U, 6U, 250U);

  expect_read(0x0400U, 1U);
  expect_read(0x0401U, 0x0407U);
  expect_read(0x0402U, 0x1234U);
  expect_read(0x0403U, 6U);
  expect_read(0x0404U, 250U);

  assert(MODBUS_REGISTER_WriteHolding(0x0284U, 1U) == 1);
  assert(MODBUS_REGISTER_WriteHolding(0x0285U, 0x0001U) == 0);
  assert(MODBUS_REGISTER_WriteHolding(0x0285U, 0xA55AU) == 1);

  expect_read(0x0280U, 1U);
  expect_read(0x0281U, MODBUS_MASTER_MAX_ITEMS);
  expect_read(0x0282U, 0U);
  expect_read(0x0283U, 1U);
}

static void test_sensor_values_and_metadata(void)
{
  uint16_t data_base = (uint16_t)(0x0080U + (2U * DATAHUB_RS485_REGS_PER_ITEM));
  uint16_t meta_base = (uint16_t)(0x0300U + (2U * 8U));

  g_sensor[2].configured = 1U;
  g_sensor[2].enabled = 1U;
  g_sensor[2].last_ok = 1U;
  g_sensor[2].slave_addr = 9U;
  g_sensor[2].function = MODBUS_MASTER_FUNCTION_HOLDING;
  g_sensor[2].quantity = 2U;
  g_sensor[2].timestamp_ms = 0x12345678UL;
  g_sensor[2].error_count = 0x9ABCDEF0UL;
  g_sensor[2].values[0] = 0x1122U;
  g_sensor[2].values[1] = 0x3344U;

  expect_read(data_base + 0U, 0x1122U);
  expect_read(data_base + 1U, 0x3344U);
  expect_read(meta_base + 0U, 9U);
  expect_read(meta_base + 1U, MODBUS_MASTER_FUNCTION_HOLDING);
  expect_read(meta_base + 2U, 2U);
  expect_read(meta_base + 3U, 0x0007U);
  expect_read(meta_base + 4U, 0x9ABCU);
  expect_read(meta_base + 5U, 0xDEF0U);
  expect_read(meta_base + 6U, 0x1234U);
  expect_read(meta_base + 7U, 0x5678U);
}

int main(void)
{
  test_removed_imu_registers();
  test_staging_configuration_and_apply();
  test_sensor_values_and_metadata();
  puts("PASS: Modbus register map RS485 tests");
  return 0;
}
