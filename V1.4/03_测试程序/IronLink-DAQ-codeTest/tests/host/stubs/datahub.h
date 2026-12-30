#ifndef TEST_DATAHUB_H
#define TEST_DATAHUB_H

#include <stdint.h>

#define DATAHUB_RS485_MAX_ITEMS       32U
#define DATAHUB_RS485_REGS_PER_ITEM   16U

typedef struct
{
  uint32_t seq;
  uint32_t timestamp_ms;
  uint32_t error_count;
  uint16_t values[DATAHUB_RS485_REGS_PER_ITEM];
  uint16_t reg_start;
  uint16_t interval_ms;
  uint8_t configured;
  uint8_t enabled;
  uint8_t slave_addr;
  uint8_t function;
  uint8_t quantity;
  uint8_t last_ok;
} DataHubRs485SensorData;

void DataHub_ClearRs485Sensors(void);
void DataHub_PublishRs485Sensor(uint8_t index, const DataHubRs485SensorData *sensor);
void DataHub_GetRs485Sensor(uint8_t index, DataHubRs485SensorData *sensor);

#endif
