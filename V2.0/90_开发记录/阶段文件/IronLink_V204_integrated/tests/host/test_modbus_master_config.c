#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "datahub.h"
#include "modbus_master.h"
#include "rs485_store.h"
#include "modbus_rtu.h"

static DataHubRs485SensorData g_sensor_snapshots[DATAHUB_RS485_MAX_ITEMS];
static uint32_t test_tick;
static int test_responses;
static Rs485Record flash[2];
static unsigned writes;
static int cut_after = -1;
static int corrupt_write;

const Rs485Record *RS485_FlashSlot(unsigned slot) { return flash + slot; }
int RS485_FlashCommit(unsigned slot, const Rs485Record *r)
{
  ++writes;
  memset(&flash[slot], 0xff, sizeof(*r));
  if (cut_after >= 0) {
    memcpy(&flash[slot], r, 32U * (unsigned)cut_after);
    return 0;
  }
  flash[slot] = *r;
  if (corrupt_write) flash[slot].entries[0].quantity ^= 1U;
  return 1;
}

static int expect_true(int condition, const char *message)
{
  if (!condition)
  {
    fprintf(stderr, "FAIL: %s\n", message);
    return 0;
  }
  return 1;
}

void DataHub_ClearRs485Sensors(void)
{
  memset(g_sensor_snapshots, 0, sizeof(g_sensor_snapshots));
}

void DataHub_PublishRs485Sensor(uint8_t index, const DataHubRs485SensorData *sensor)
{
  if ((index < DATAHUB_RS485_MAX_ITEMS) && (sensor != NULL))
  {
    g_sensor_snapshots[index] = *sensor;
    g_sensor_snapshots[index].seq++;
  }
}

void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *sensor)
{
  if ((index < DATAHUB_RS485_MAX_ITEMS) && (sensor != NULL))
  {
    *sensor = g_sensor_snapshots[index];
  }
}

uint32_t HAL_GetTick(void)
{
  return test_tick;
}

void vTaskDelay(uint32_t ticks)
{
  test_tick += ticks;
}

int RS485_UART_Configure(uint8_t settings)
{
  (void)settings;
  return 1;
}

int RS485_UART_TryReceiveFrame(uint8_t *dst, uint16_t capacity, uint16_t *length)
{
  static const uint8_t wrong[] = { 2U, 3U, 2U, 0U, 5U, 0U, 0U };
  static const uint8_t right[] = { 1U, 3U, 2U, 0U, 42U, 0U, 0U };
  const uint8_t *src;
  uint16_t crc;
  if (test_responses == 0) return 0;
  src = test_responses-- == 2 ? wrong : right;
  if (capacity < sizeof(right)) return -1;
  memcpy(dst, src, sizeof(right));
  crc = MODBUS_RTU_Crc16(dst, 5U);
  dst[5] = (uint8_t)crc; dst[6] = (uint8_t)(crc >> 8);
  *length = sizeof(right);
  return 1;
}

int RS485_UART_Send(const uint8_t *data, uint16_t length, uint32_t timeout_ms)
{
  (void)data;
  (void)length;
  (void)timeout_ms;
  test_responses = 2;
  return 1;
}

void RS485_UART_DiagnosticMarkFrame(uint8_t valid)
{
  (void)valid;
}

uint16_t MODBUS_RTU_Crc16(const uint8_t *data, uint16_t length)
{
  uint16_t crc = 0xffffU;
  while (length--) { unsigned bit; crc ^= *data++; for (bit=0; bit<8; bit++) crc = (uint16_t)((crc >> 1) ^ ((crc & 1U) ? 0xA001U : 0U)); }
  return crc;
}

static ModbusMasterPollEntry make_entry(uint8_t slave,
                                        uint8_t function,
                                        uint16_t start,
                                        uint16_t quantity,
                                        uint16_t interval)
{
  ModbusMasterPollEntry entry;

  memset(&entry, 0, sizeof(entry));
  entry.enabled = 1U;
  entry.slave_addr = slave;
  entry.function = function;
  entry.reg_start = start;
  entry.quantity = quantity;
  entry.interval_ms = interval;
  return entry;
}

static int test_invalid_staging_does_not_replace_active_table(void)
{
  ModbusMasterPollEntry valid = make_entry(1U, 0x03U, 0x0010U, 4U, 100U);
  ModbusMasterPollEntry invalid = make_entry(2U, 0x06U, 0x0020U, 2U, 100U);
  ModbusMasterPollEntry readback;
  uint32_t generation;

  MODBUS_MASTER_Init();
  if (!expect_true(MODBUS_MASTER_StageEntry(0U, &valid) != 0, "valid entry must stage")) return 0;
  if (!expect_true(MODBUS_MASTER_SetStagedCount(1U) != 0, "valid count must stage")) return 0;
  if (!expect_true(MODBUS_MASTER_ApplyStaged() != 0, "valid table must apply")) return 0;
  generation = MODBUS_MASTER_GetConfigGeneration();

  if (!expect_true(MODBUS_MASTER_StageEntry(0U, &invalid) != 0, "invalid entry may be staged before atomic validation")) return 0;
  if (!expect_true(MODBUS_MASTER_ApplyStaged() == 0, "invalid function must reject apply")) return 0;
  if (!expect_true(MODBUS_MASTER_GetConfigGeneration() == generation,
                   "rejected apply must preserve generation")) return 0;
  if (!expect_true(MODBUS_MASTER_GetActiveEntry(0U, &readback) != 0,
                   "active entry must remain readable")) return 0;
  return expect_true(readback.slave_addr == 1U && readback.function == 0x03U,
                     "rejected apply must preserve previous active table");
}

static int test_round_robin_and_failure_reschedule(void)
{
  ModbusMasterPollEntry first = make_entry(1U, 0x03U, 0U, 2U, 100U);
  ModbusMasterPollEntry second = make_entry(2U, 0x04U, 0U, 2U, 200U);
  ModbusMasterPollEntry selected;
  uint16_t values[MODBUS_MASTER_REGS_PER_ITEM] = { 0x1111U, 0x2222U };
  uint8_t slot = 0xFFU;

  MODBUS_MASTER_Init();
  MODBUS_MASTER_StageEntry(0U, &first);
  MODBUS_MASTER_StageEntry(1U, &second);
  MODBUS_MASTER_SetStagedCount(2U);
  if (!expect_true(MODBUS_MASTER_ApplyStaged() != 0, "two-entry table must apply")) return 0;

  if (!expect_true(MODBUS_MASTER_TakeDue(0U, &slot, &selected) != 0 && slot == 0U,
                   "first due item must be slot 0")) return 0;
  MODBUS_MASTER_Complete(slot, 0U, NULL, 0U, 0U);
  if (!expect_true(g_sensor_snapshots[0].last_ok == 0U && g_sensor_snapshots[0].error_count == 1U,
                   "failed item must publish one error")) return 0;

  if (!expect_true(MODBUS_MASTER_TakeDue(0U, &slot, &selected) != 0 && slot == 1U,
                   "failed slot must not starve second due item")) return 0;
  MODBUS_MASTER_Complete(slot, 1U, values, 2U, 0U);
  if (!expect_true(g_sensor_snapshots[1].last_ok == 1U && g_sensor_snapshots[1].values[1] == 0x2222U,
                   "successful item values must publish")) return 0;

  if (!expect_true(MODBUS_MASTER_TakeDue(50U, &slot, &selected) == 0,
                   "neither item may retry before its interval")) return 0;
  return expect_true(MODBUS_MASTER_TakeDue(100U, &slot, &selected) != 0 && slot == 0U,
                     "failed item must retry at configured interval");
}

static int test_persistent_table(void)
{
  int ok = 1;
  unsigned i, before;
  uint8_t slot;
  ModbusMasterPollEntry first = make_entry(2U, 3U, 0x0300U, 2U, 500U);
  ModbusMasterPollEntry second = make_entry(7U, 4U, 0x0042U, 16U, 1000U);
  ModbusMasterPollEntry restored;
  first.reserved = 0x54U;
  second.enabled = 0U;
  second.reserved = 0x21U;
  memset(flash, 0xff, sizeof(flash));
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_StorageStatus() == MODBUS_RS485_EMPTY, "blank device");
  MODBUS_MASTER_StageEntry(0U, &first);
  MODBUS_MASTER_StageEntry(1U, &second);
  MODBUS_MASTER_SetStagedCount(2U);
  ok &= expect_true(MODBUS_MASTER_ApplyStaged(), "save both entries");
  before = writes;
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_StorageStatus() == MODBUS_RS485_SAVED &&
      MODBUS_MASTER_GetConfigGeneration()==1U &&
      MODBUS_MASTER_GetActiveEntry(1U, &restored) && !memcmp(&restored,&second,sizeof(second)) &&
      MODBUS_MASTER_GetStagedEntry(0U, &restored) && !memcmp(&restored,&first,sizeof(first)) &&
      MODBUS_MASTER_TakeDue(10,&slot,&restored) && slot==0U && restored.reserved==0x54U &&
      g_sensor_snapshots[0].slave_addr==2U && g_sensor_snapshots[1].configured,
      "reload all serial fields and resume without PC");
  ok &= expect_true(MODBUS_MASTER_ApplyStaged() && before==writes, "unchanged, no erase");
  first.interval_ms=750U;
  for (cut_after=0; cut_after<11; ++cut_after) {
    MODBUS_MASTER_StageEntry(0U,&first);
    ok &= expect_true(!MODBUS_MASTER_ApplyStaged() &&
        MODBUS_MASTER_GetActiveEntry(0,&restored) && restored.interval_ms==500U, "failed save retains RAM");
    MODBUS_MASTER_Init();
    ok &= expect_true(MODBUS_MASTER_GetStagedEntry(0,&restored) && restored.interval_ms==500U,
                      "interrupted write retains previous committed table");
  }
  cut_after=-1;
  MODBUS_MASTER_StageEntry(0U,&first);
  corrupt_write=1;
  ok &= expect_true(!MODBUS_MASTER_ApplyStaged(), "bad readback rejected");
  corrupt_write=0;
  ok &= expect_true(MODBUS_MASTER_ApplyStaged(), "second save");
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_GetConfigGeneration()==2 &&
      MODBUS_MASTER_GetActiveEntry(0,&restored) && restored.interval_ms==750U, "newest slot");
  flash[1].entries[0].interval_ms++;
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_GetConfigGeneration()==1 &&
      MODBUS_MASTER_GetActiveEntry(0,&restored) && restored.interval_ms==500U, "CRC fallback");
  flash[0].crc ^= 1U;
  MODBUS_MASTER_Init();
  ok &= expect_true(!MODBUS_MASTER_GetActiveCount() &&
      MODBUS_MASTER_StorageStatus()==MODBUS_RS485_DAMAGED, "two corrupt slots do not poll");
  for (i=0; i<32U; ++i) {
    first.slave_addr=(uint8_t)(i+1U);
    MODBUS_MASTER_StageEntry((uint8_t)i,&first);
  }
  MODBUS_MASTER_SetStagedCount(32U);
  ok &= expect_true(MODBUS_MASTER_ApplyStaged(), "32 sensors");
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_GetActiveEntry(31,&restored) && restored.slave_addr==32U, "last sensor");
  MODBUS_MASTER_SetStagedCount(0U);
  ok &= expect_true(MODBUS_MASTER_ApplyStaged(), "save empty table");
  MODBUS_MASTER_Init();
  ok &= expect_true(!MODBUS_MASTER_GetActiveCount() && !MODBUS_MASTER_GetStagedCount() &&
                    MODBUS_MASTER_StorageStatus()==MODBUS_RS485_SAVED, "empty stays empty");
  return ok;
}

int main(void)
{
  int ok = 1;

  ok &= test_invalid_staging_does_not_replace_active_table();
  ok &= test_round_robin_and_failure_reschedule();
  MODBUS_MASTER_Init();
  ok &= expect_true(MODBUS_MASTER_GetActiveCount()==2 && MODBUS_MASTER_GetStagedCount()==2,
                    "reset must restore both active and staged RS485 configuration");
  {
    ModbusMasterPollEntry e = make_entry(1U, 3U, 0U, 1U, 500U);
    MODBUS_MASTER_Init(); test_tick = 0U; test_responses = 0;
    MODBUS_MASTER_StageEntry(0U, &e); MODBUS_MASTER_SetStagedCount(1U); MODBUS_MASTER_ApplyStaged();
    MODBUS_MASTER_Poll(0U);
    ok &= expect_true(g_sensor_snapshots[0].last_ok && g_sensor_snapshots[0].values[0] == 42U,
                      "unrelated frame must not mask the subsequent valid sensor response");
  }
  ok &= test_persistent_table();
  if (!ok)
  {
    return 1;
  }
  puts("PASS: Modbus master configuration tests");
  return 0;
}
