#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "datahub.h"
#include "modbus_master.h"
#include "modbus_register_map.h"
#include "rs485_uart.h"
#include "ad7606_service.h"
#include "bsp_current_input.h"

#include "bsp_motion.h"
#include "board_v2.h"
#include "modbus_tcp.h"
#include "io_logic_protocol.h"
#include "wifi_frame.h"

uint16_t IO_LOGIC_PROTOCOL_Handle(uint8_t address, const uint8_t *p, uint16_t n,
                                  uint8_t *response, uint16_t capacity)
{
  (void)address; (void)p; (void)n; (void)response; (void)capacity;
  assert(0); /* No logic download during a read-only poll. */
  return 0;
}

uint16_t BSP_MOTION_GetServoUs(uint8_t channel) { return 1300U + channel; }
int16_t BSP_MOTION_GetMotorPermille(uint8_t channel) { return channel == 1U ? -250 : 600; }
#if BOARD_V2_ENABLE_CELLULAR
#include "cellular.h"
int Cell_Read(uint16_t addr, uint16_t *v)
{
  *v = addr == 0x0290 ? 0x4C01 : 99;
  return addr >= 0x0290 && addr <= 0x029F;
}
#endif
int BSP_MOTION_IsReady(void) { return 1; }
uint8_t BSP_MOTION_ReadAB(void) { return 2U; }

static uint8_t current_ok;
static unsigned digital_reads, adc_reads, pair_reads, stats_reads, sensor_reads;
static uint64_t counter;
int BSP_CURRENT_INPUT_GetPair(BSP_CurrentReading out[2])
{
  ++pair_reads;
  out[0] = BSP_CURRENT_INPUT_Convert(current_ok ? 12313U : 0U);
  out[1] = BSP_CURRENT_INPUT_Convert(current_ok ? 61563U : 0U);
  return current_ok;
}
int BSP_CURRENT_INPUT_Get(uint8_t index, BSP_CurrentReading *out)
{
  *out = BSP_CURRENT_INPUT_Convert(current_ok ? (index ? 61563U : 12313U) : 0U);
  return current_ok;
}

static DataHubRs485SensorData g_sensor[DATAHUB_RS485_MAX_ITEMS];
static ModbusMasterPollEntry g_staged[MODBUS_MASTER_MAX_ITEMS];
static ModbusMasterPollEntry g_active[MODBUS_MASTER_MAX_ITEMS];
static uint8_t g_staged_count;
static uint8_t g_active_count;
static uint32_t g_generation;

void DataHub_GetAd7606(DataHubAd7606Data *ad7606)
{
  memset(ad7606, 0, sizeof(*ad7606));
  ++adc_reads;
  ad7606->raw[0] = -123;
  ad7606->raw[3] = 789;
}
void DataHub_GetDigitalIo(DataHubDigitalIoData *digital_io) {
  ++digital_reads;
  memset(digital_io, 0, sizeof(*digital_io));
  digital_io->pulse_count[0] = counter++;
}
uint16_t DataHub_GetRs485OnlineMask(void) { return 0x1234U; }
void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *sensor)
{
  ++sensor_reads;
  *sensor = g_sensor[index];
}

void AD7606_SERVICE_GetDiagnostics(AD7606_SERVICE_Diagnostics *diagnostics)
{
  diagnostics->health = 0;
}

void RS485_UART_GetStats(RS485_UART_Stats *stats) { ++stats_reads; memset(stats, 0, sizeof(*stats)); }
uint8_t DIGITAL_IO_SERVICE_GetExternalMode(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetOutputMask(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetCurrentMode(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetRunState(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetStatusFlags(void) { return 0U; }
uint8_t IO_LOGIC_ENGINE_GetFreqClass(uint8_t channel) { (void)channel; return 0U; }
uint16_t IO_LOGIC_ENGINE_GetAoVoltageMv(void) { return 0U; }
uint16_t IO_LOGIC_ENGINE_GetAoCurrentUa(void) { return 0U; }
static uint16_t remote_command;
void IO_LOGIC_ENGINE_SetRemoteCommand(uint16_t cmd) { remote_command = cmd; }
uint16_t IO_LOGIC_ENGINE_GetRemoteCommand(void) { return remote_command; }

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
uint16_t MODBUS_MASTER_StorageStatus(void) { return MODBUS_RS485_SAVED; }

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
  expect_read(0x0007U, 0x0200U);
#if BOARD_V2_ENABLE_CELLULAR
  expect_read(0x0290U, 0x4C01U);
  expect_read(0x029FU, 99U);
#else
  for (unsigned a = 0x0290U; a <= 0x029FU; ++a)
    assert(!MODBUS_REGISTER_ReadHolding(a, &value));
#endif
  assert(!MODBUS_REGISTER_IsWritable(0x0290U));
  expect_read(0x0008U, 0x0033U);
  expect_read(0x0009U, 0x003FU);
  expect_read(0x000AU, 0U);
  expect_read(0x000BU, 0x0102U);
  expect_read(0x0010U, 0U);
  current_ok = 1U;
  expect_read(0x000AU, 3U);
  expect_read(0x0010U, 2032U);
  expect_read(0x0011U, 10158U);
  expect_read(0x0012U, (uint16_t)-123);
  expect_read(0x0015U, 789U);
  expect_read(0x0016U, 0U);
  expect_read(0x0017U, 0U);
  expect_read(0x0018U, 12313U);
  expect_read(0x0019U, 61563U);
  expect_read(0x001AU, 4000U);
  expect_read(0x001BU, 20000U);
  assert(!MODBUS_REGISTER_IsWritable(0x001AU));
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
  expect_read(0x0285U, 0x52A1U);
  assert(MODBUS_REGISTER_WriteHolding(0x0402U, 0x2222U));
  expect_read(0x0402U, 0x2222U);
  expect_read(0x0502U, 0x1234U);
  assert(!MODBUS_REGISTER_IsWritable(0x0502U));
  assert(!MODBUS_REGISTER_WriteHolding(0x0502U, 0xABCDU));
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

static void test_read_coherence(void)
{
  uint8_t req[] = {0,1,0,0,0,6,1,3,0,0x40,0,4};
  uint8_t res[MODBUS_TCP_MAX_ADU_SIZE];
  assert(!MODBUS_REGISTER_ReadBlock(0, 1, NULL, 2));
  assert(!MODBUS_REGISTER_ReadBlock(0, 1, res, 1));
  assert(!MODBUS_REGISTER_ReadBlock(0, 0, res, sizeof res));
  assert(!MODBUS_REGISTER_ReadBlock(0xffff, 2, res, sizeof res));
  assert(!MODBUS_REGISTER_ReadBlock(0x80, 126, res, sizeof res));
  counter=0x1234ffffffffffffULL;
  digital_reads = 0;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==17);
  assert(il_get16(res+9)==0x1234 && il_get16(res+11)==0xffff &&
         il_get16(res+13)==0xffff && il_get16(res+15)==0xffff);
  assert(digital_reads==1);
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==17);
  assert(il_get16(res+9)==0x1235 && il_get16(res+15)==0 && digital_reads==2);
  req[9]=0x60;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==17 && stats_reads==1);
  sensor_reads=0;
  g_sensor[0].values[15]=100;
  g_sensor[1].values[0]=200;
  req[9]=0x8e; req[11]=4;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==17);
  assert(il_get16(res+11)==100 && il_get16(res+13)==200 && sensor_reads==2);
  req[9]=0x80; req[11]=125;
  sensor_reads=0;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==259 && sensor_reads==8);
  req[8]=3; req[9]=0; req[11]=16;
  sensor_reads=0;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==41 && sensor_reads==2);
  req[8]=0; req[9]=0x1f; req[11]=2;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9 && res[7]==0x83 && res[8]==2);
}

static void test_integrated_read(void)
{
  uint8_t req[] = {0x12,0x34,0,0,0,6,1,3,0,0,0,32};
  uint8_t res[MODBUS_TCP_MAX_ADU_SIZE];
  adc_reads=pair_reads=digital_reads=0;
  assert(il_read(req, sizeof req));
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res) == 73U);
  assert(il_get16(res+9+2*4)==0x1234U);
  assert(adc_reads==1 && pair_reads==1 && digital_reads==1);
  assert(il_get16(res)==0x1234 && il_get16(res+4)==67 && res[7]==3 && res[8]==64);
  for (unsigned i=0; i<4; ++i)
    assert(il_get16(res+9+2*(12+i))==1301U+i);
  assert(il_get16(res+9+2*28)==(uint16_t)-250 && il_get16(res+9+2*29)==600);
  assert(il_get16(res+9+2*30)==0x0200U && il_get16(res+9+2*31)==BOARD_FW_PATCH);
  req[7]=6;
  for (unsigned i=0; i<32; ++i) {
    if (i==5) continue;
    req[9]=(uint8_t)i;
    assert(!il_control(req, sizeof req));
    assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
    assert(res[7]==0x86 && res[8]==2);
  }
#if !BOARD_V2_ENABLE_CELLULAR
  req[7]=3; req[8]=2; req[9]=0x90; req[11]=16;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
  assert(res[7]==0x83 && res[8]==2);
  req[7]=0x43;
  assert(MODBUS_TCP_HandleAdu(req,sizeof req,res,sizeof res)==9U);
  assert(res[7]==0xc3 && res[8]==1);
#endif
}

int main(void)
{
  test_read_coherence();
  test_integrated_read();
  uint16_t v, i;
  assert(MODBUS_REGISTER_WriteHolding(5U, 0x7E7DU) == 1);
  expect_read(5U, 0x7E7DU);
  expect_read(7U, 0x0200U);
  for (i = 0; i < 12; ++i) {
    assert(MODBUS_REGISTER_ReadHolding(i, &v));
    assert(MODBUS_REGISTER_ReadHolding(0x10U+i, &v));
  }
  for (i = 0; i < 5; ++i) assert(MODBUS_REGISTER_ReadHolding(0x77U+i, &v));
  test_removed_imu_registers();
  test_staging_configuration_and_apply();
  test_sensor_values_and_metadata();
  puts("PASS: Modbus register map RS485 tests");
  return 0;
}
